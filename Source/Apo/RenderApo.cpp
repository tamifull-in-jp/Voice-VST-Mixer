// RenderApo v0.64.10 - render-endpoint absorption APO (GFX slot).
//
// Installed (by RenderApoInstaller.h) into the GFX slot of an UNUSED
// render endpoint (e.g. an idle HDMI / optical / spare interface
// output). The user routes the game output to that endpoint; while
// TVVSM is receiving (shared-memory receiver heartbeat fresh, see
// RenderApoShared.h) this APO silences the endpoint and writes the
// front L/R, resampled to 48 kHz stereo float32, into the shared ring
// for TVVSM to EQ and play into the ear bus. That avoids the doubling
// that process loopback cannot avoid (it taps after the session
// volume, so muting the original also mutes the capture). When TVVSM
// is absent/dead the APO is pure passthrough (fail-safe; the endpoint
// is unused, so passthrough still cannot double).
//
// GFX is the post-mix, single-instance slot, which is what absorption
// wants. Whether GFX alone is adopted by the graph on every driver is
// NOT yet proven on real hardware (the microphone APO only proved
// LFX): every adoption step logs to
// %ProgramData%\TVVSMRenderApo\render-render-apo.log so "never loaded" is
// distinguishable from "loaded but not absorbing". If GFX does not
// take, the next step is an LFX variant (see MANUAL.md).
//
// Structure, COM aggregation, format handling (float32 / PCM16 /
// PCM24 packed / PCM24-in-32 / PCM32) and logging follow the proven
// microphone APO (ApoProbe.cpp v0.2.0): audiodg aggregates APOs into
// its controlling unknown, so aggregation is implemented with a
// separate non-delegating IUnknown; refusing it means the APO is
// never instantiated. This DLL has its own CLSID, its own shared
// memory and its own log, and never touches the microphone APO.
// Loaded by audiodg.exe inside the Windows audio engine. Real-time
// rules: APOProcess must not allocate, lock, do file/registry I/O,
// or block.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <objbase.h>
#include <audioenginebaseapo.h>
#include <audiomediatype.h>
#include <mmreg.h>
#include <atomic>
#include <new>  // std::nothrow
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include "RenderApoShared.h"

// {B8E2F1A4-3C6D-4E9A-9F21-5D8A6C3B7E10} (own CLSID, distinct from the
// microphone APO {3A9A749C-...} so the two never collide)
static const CLSID CLSID_RenderApo =
    {0xb8e2f1a4, 0x3c6d, 0x4e9a, {0x9f, 0x21, 0x5d, 0x8a, 0x6c, 0x3b, 0x7e, 0x10}};
static const wchar_t* kClsidText = L"{B8E2F1A4-3C6D-4E9A-9F21-5D8A6C3B7E10}";
static const wchar_t* kFriendlyName = L"TVVSM Render APO (absorb)";
// Effect ID reported by IAudioSystemEffects2::GetEffectsList (own GUID,
// generated for this prototype; not a Microsoft AUDIO_EFFECT_TYPE_* value).
// {C4A7D92E-8B15-4F60-A3C9-1E6B5D204F87}
static const GUID kEffectId =
    {0xc4a7d92e, 0x8b15, 0x4f60, {0xa3, 0xc9, 0x1e, 0x6b, 0x5d, 0x20, 0x4f, 0x87}};
// Unique nonzero writer-claim id per APO instance (RenderApoShared.h).
static uint32_t NextClaimId() {
    static std::atomic<uint32_t> counter{0};
    uint32_t id = (uint32_t)GetCurrentProcessId() * 2654435761u ^
                  (counter.fetch_add(1) + 1) * 40503u ^
                  (uint32_t)GetTickCount64();
    return id != 0 ? id : 1;
}
static std::atomic<long> g_objectCount{0};
static std::atomic<long> g_lockCount{0};
static HMODULE g_module = nullptr;

// Non-real-time logging only (DllGetClassObject / QueryInterface failures /
// CreateInstance / GetRegistrationProperties / Is*FormatSupported /
// Initialize / LockForProcess / UnlockForProcess / GetEffectsList).
// Never called from APOProcess.
static void LogLine(const wchar_t* text) {
    wchar_t dir[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"ProgramData", dir, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return;
    wchar_t path[MAX_PATH];
    if (swprintf_s(path, L"%s\\TVVSMRenderApo\\render-render-apo.log", dir) < 0) return;
    HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(h, &size) && size.QuadPart == 0) {
        const unsigned char bom[2] = {0xFF, 0xFE};
        DWORD bw = 0; WriteFile(h, bom, 2, &bw, nullptr);
    } else if (size.QuadPart > 1024 * 1024) {
        CloseHandle(h);
        h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                        nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h == INVALID_HANDLE_VALUE) return;
        const unsigned char bom[2] = {0xFF, 0xFE};
        DWORD bw = 0; WriteFile(h, bom, 2, &bw, nullptr);
    }
    SYSTEMTIME st; GetLocalTime(&st);
    wchar_t line[1024];
    int len = swprintf_s(line, L"%04d-%02d-%02d %02d:%02d:%02d pid=%lu %s\r\n",
                         st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond,
                         GetCurrentProcessId(), text);
    if (len > 0) {
        // Write UTF-16LE; the manual tells the user to open it as Unicode.
        DWORD written = 0;
        WriteFile(h, line, (DWORD)len * sizeof(wchar_t), &written, nullptr);
    }
    CloseHandle(h);
}

static void FormatGuid(const GUID& g, wchar_t* buf, size_t count) {
    swprintf_s(buf, count,
               L"{%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}",
               g.Data1, g.Data2, g.Data3,
               g.Data4[0], g.Data4[1], g.Data4[2], g.Data4[3],
               g.Data4[4], g.Data4[5], g.Data4[6], g.Data4[7]);
}

// --- Repeated-line suppression (v0.1.7) --------------------------------------
// The v0.1.6 failure mode was a retry loop (283 DllGetClassObject lines).
// Logging every retry would flood render-apo.log and push the first, most useful
// lines out of the status tail, so identical diagnostic lines are logged
// only at seen=1,2,3,10,100,1000,... Each logged line carries seen= and
// suppressed= (how many identical lines were skipped since the last one
// shown), so the repetition itself stays visible and countable.
// Key = tag + up to two GUIDs + optional hr + an extra signature word.
// The table is fixed-size and the lock is held only for the table update,
// never during file I/O. Non-real-time paths only; never APOProcess.
// If the table ever fills (128 distinct keys in one audiodg lifetime),
// new keys are suppressed rather than flooding the log.
// Plain POD with no initializers: the static table below is zero-initialized
// (used=false, seen=0), so DLL load needs no dynamic initialization for it.
struct SuppressedLogEntry {
    // Longest tag is "IsOutputFormatSupported REJECT requested-vs-opposite"
    // (52 chars); the buffer must hold it whole or the stored truncated
    // tag would never match and every call would take a fresh entry.
    wchar_t tag[80];
    GUID guidA;
    GUID guidB;
    bool hasGuidA;
    bool hasGuidB;
    HRESULT hr;
    bool hasHr;
    unsigned long long extra;
    long seen;
    long lastLoggedSeen;
    bool used;
};
static SuppressedLogEntry g_suppressedLog[128];
static SRWLOCK g_suppressedLogLock = SRWLOCK_INIT;

static bool ClaimSuppressedLog(const wchar_t* tag, const GUID* guidA,
                               const GUID* guidB, HRESULT hr, bool hasHr,
                               unsigned long long extra,
                               long& seenOut, long& suppressedOut) {
    seenOut = 0;
    suppressedOut = 0;
    AcquireSRWLockExclusive(&g_suppressedLogLock);
    SuppressedLogEntry* entry = nullptr;
    SuppressedLogEntry* freeEntry = nullptr;
    for (auto& e : g_suppressedLog) {
        if (!e.used) {
            if (!freeEntry) freeEntry = &e;
            continue;
        }
        if (wcscmp(e.tag, tag) != 0 || e.hasHr != hasHr ||
            (hasHr && e.hr != hr) || e.extra != extra ||
            e.hasGuidA != (guidA != nullptr) ||
            e.hasGuidB != (guidB != nullptr))
            continue;
        if (guidA && !IsEqualGUID(e.guidA, *guidA)) continue;
        if (guidB && !IsEqualGUID(e.guidB, *guidB)) continue;
        entry = &e;
        break;
    }
    if (!entry) {
        if (!freeEntry) { // table full: fail closed for log volume
            ReleaseSRWLockExclusive(&g_suppressedLogLock);
            return false;
        }
        entry = freeEntry;
        entry->used = true;
        wcsncpy_s(entry->tag, tag, _TRUNCATE);
        if (guidA) { entry->guidA = *guidA; entry->hasGuidA = true; }
        if (guidB) { entry->guidB = *guidB; entry->hasGuidB = true; }
        entry->hr = hr;
        entry->hasHr = hasHr;
        entry->extra = extra;
    }
    entry->seen += 1;
    seenOut = entry->seen;
    bool log = seenOut <= 3;
    if (!log) {
        long v = seenOut;
        while (v % 10 == 0) v /= 10;
        log = (v == 1); // 10, 100, 1000, ...
    }
    if (log) {
        suppressedOut = seenOut - entry->lastLoggedSeen - 1;
        entry->lastLoggedSeen = seenOut;
    }
    ReleaseSRWLockExclusive(&g_suppressedLogLock);
    return log;
}

// Human-readable name for the IIDs this DLL can be asked for; anything else
// is reported as "unknown" and identified by its GUID in the same line.
static const wchar_t* KnownIidName(REFIID riid) {
    if (IsEqualIID(riid, IID_IUnknown)) return L"IUnknown";
    if (IsEqualIID(riid, IID_IClassFactory)) return L"IClassFactory";
    if (IsEqualIID(riid, __uuidof(IAudioProcessingObject)))
        return L"IAudioProcessingObject";
    if (IsEqualIID(riid, __uuidof(IAudioProcessingObjectRT)))
        return L"IAudioProcessingObjectRT";
    if (IsEqualIID(riid, __uuidof(IAudioProcessingObjectConfiguration)))
        return L"IAudioProcessingObjectConfiguration";
    if (IsEqualIID(riid, __uuidof(IAudioSystemEffects2)))
        return L"IAudioSystemEffects2";
    if (IsEqualIID(riid, __uuidof(IAudioSystemEffects)))
        return L"IAudioSystemEffects";
    return L"unknown";
}

// One suppressed line for a QueryInterface failure (either object).
static void LogQueryInterfaceFailure(const wchar_t* tag, REFIID riid, HRESULT hr) {
    long seen = 0, suppressed = 0;
    if (!ClaimSuppressedLog(tag, &riid, nullptr, hr, true, 0, seen, suppressed))
        return;
    wchar_t guid[48];
    FormatGuid(riid, guid, 48);
    wchar_t buf[320];
    swprintf_s(buf, L"%s v0.64.10 hr=0x%08lX riid=%s name=%s seen=%ld suppressed=%ld",
               tag, (unsigned long)hr, guid, KnownIidName(riid), seen, suppressed);
    LogLine(buf);
}

// Audio signal processing mode GUIDs (ksmedia.h AUDIO_SIGNALPROCESSINGMODE_*).
static const wchar_t* ModeName(const GUID& mode) {
    static const GUID kDefault =
        {0xc18e2f7e, 0x933d, 0x4965, {0xb7, 0xd1, 0x1e, 0xef, 0x22, 0x8d, 0x2a, 0xf3}};
    static const GUID kCommunications =
        {0x98951333, 0xb9cd, 0x48b1, {0xa0, 0xa3, 0xff, 0x40, 0x68, 0x2d, 0x73, 0xf7}};
    static const GUID kMedia =
        {0x4780004e, 0x7133, 0x41d8, {0x8c, 0x74, 0x66, 0x0d, 0xad, 0xd2, 0xc0, 0xee}};
    static const GUID kRaw =
        {0x9e90ea20, 0xb493, 0x4fd1, {0xa1, 0xa8, 0x7e, 0x13, 0x61, 0xa9, 0x56, 0xcf}};
    static const GUID kSpeech =
        {0xfc1cfc9b, 0xb9d6, 0x4cfa, {0xb5, 0xe0, 0x4b, 0xb2, 0x16, 0x68, 0x78, 0xb2}};
    static const GUID kMovie =
        {0xb26feb0d, 0xec94, 0x477c, {0x94, 0x94, 0xd1, 0xab, 0x8e, 0x75, 0x3f, 0x6e}};
    if (IsEqualGUID(mode, kDefault)) return L"DEFAULT";
    if (IsEqualGUID(mode, kCommunications)) return L"COMMUNICATIONS";
    if (IsEqualGUID(mode, kMedia)) return L"MEDIA";
    if (IsEqualGUID(mode, kRaw)) return L"RAW";
    if (IsEqualGUID(mode, kSpeech)) return L"SPEECH";
    if (IsEqualGUID(mode, kMovie)) return L"MOVIE";
    return L"unknown-mode";
}

// --- Format handling ---------------------------------------------------------
// Input and output must be the identical format (same kind / container /
// valid bits / channels / rate); APO_FLAG_*_MUST_MATCH says the same.
// Stream slots normally run float32; GFX may run the device format, so PCM
// integer containers are supported too. Anything else is refused, as before.
enum class SampleKind { Unsupported, Float32, Pcm16, Pcm24Packed, Pcm24In32, Pcm32 };

struct FormatInfo {
    SampleKind kind = SampleKind::Unsupported;
    UINT32 channels = 0;
    UINT32 rate = 0;
    UINT32 containerBytes = 0;
    UINT32 validBits = 0;
    WORD formatTag = 0;      // WAVEFORMATEX wFormatTag (0 if unavailable)
    GUID subtype{};          // resolved subtype (extensible SubFormat or tag)
    bool supported = false;
};

static const wchar_t* KindName(SampleKind kind) {
    switch (kind) {
        case SampleKind::Float32: return L"float32";
        case SampleKind::Pcm16: return L"pcm16";
        case SampleKind::Pcm24Packed: return L"pcm24packed";
        case SampleKind::Pcm24In32: return L"pcm24in32";
        case SampleKind::Pcm32: return L"pcm32";
        default: return L"unsupported";
    }
}

// KSDATAFORMAT_SUBTYPE_PCM / _IEEE_FLOAT: {0000000x-0000-0010-8000-00AA00389B71}
static GUID SubtypeGuid(DWORD first) {
    GUID g = {first, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
    return g;
}

static FormatInfo ParseFormat(IAudioMediaType* type) {
    FormatInfo info;
    if (!type) return info;
    UNCOMPRESSEDAUDIOFORMAT fmt{};
    if (FAILED(type->GetUncompressedAudioFormat(&fmt))) return info;
    info.channels = fmt.dwSamplesPerFrame;
    info.rate = (UINT32)(fmt.fFramesPerSecond + 0.5f);
    info.containerBytes = fmt.dwBytesPerSampleContainer;
    info.validBits = fmt.dwValidBitsPerSample;

    // Resolve the sample subtype. Prefer WAVEFORMATEXTENSIBLE SubFormat,
    // then the plain format tag, then UNCOMPRESSEDAUDIOFORMAT.guidFormatType.
    bool haveSubtype = false;
    const WAVEFORMATEX* wfx = type->GetAudioFormat();
    if (wfx) {
        info.formatTag = wfx->wFormatTag;
        if (wfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
            wfx->cbSize >= sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX)) {
            auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(wfx);
            info.subtype = ext->SubFormat;
            haveSubtype = true;
        } else if (wfx->wFormatTag == WAVE_FORMAT_PCM) {
            info.subtype = SubtypeGuid(1);
            haveSubtype = true;
        } else if (wfx->wFormatTag == WAVE_FORMAT_IEEE_FLOAT) {
            info.subtype = SubtypeGuid(3);
            haveSubtype = true;
        }
    }
    if (!haveSubtype) {
        info.subtype = fmt.guidFormatType;
        haveSubtype = true;
    }

    const bool isFloat = IsEqualGUID(info.subtype, SubtypeGuid(3)) != FALSE;
    const bool isPcm = IsEqualGUID(info.subtype, SubtypeGuid(1)) != FALSE;
    // validBits 0 means "not specified" in some format descriptions; treat it
    // as the full container width. Any other mismatch is refused.
    const UINT32 valid = info.validBits == 0 ? info.containerBytes * 8 : info.validBits;
    if (isFloat && info.containerBytes == 4 && valid == 32)
        info.kind = SampleKind::Float32;
    else if (isPcm && info.containerBytes == 2 && valid == 16)
        info.kind = SampleKind::Pcm16;
    else if (isPcm && info.containerBytes == 3 && valid == 24)
        info.kind = SampleKind::Pcm24Packed;
    else if (isPcm && info.containerBytes == 4 && valid == 24)
        info.kind = SampleKind::Pcm24In32; // left-justified in a 32-bit container
    else if (isPcm && info.containerBytes == 4 && valid == 32)
        info.kind = SampleKind::Pcm32;

    info.supported = info.kind != SampleKind::Unsupported &&
                     info.channels >= 1 && info.channels <= 32 &&
                     fmt.fFramesPerSecond >= 8000.0f &&
                     fmt.fFramesPerSecond <= 384000.0f;
    return info;
}

static bool SameFormat(const FormatInfo& a, const FormatInfo& b) {
    return a.kind == b.kind && a.channels == b.channels && a.rate == b.rate &&
           a.containerBytes == b.containerBytes && a.validBits == b.validBits;
}

static unsigned long long FormatSignature(const FormatInfo& f) {
    unsigned long long h = 1469598103934665603ull;
    auto mix = [&h](unsigned long long v) {
        h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    };
    mix((unsigned long long)f.kind);
    mix(f.channels);
    mix(f.rate);
    mix(f.containerBytes);
    mix(f.validBits);
    mix(f.formatTag);
    mix(f.supported ? 1 : 0);
    return h;
}

static void LogFormat(const wchar_t* label, const FormatInfo& f) {
    long seen = 0, suppressed = 0;
    if (!ClaimSuppressedLog(label, &f.subtype, nullptr, 0, false,
                            FormatSignature(f), seen, suppressed))
        return;
    wchar_t subtype[48];
    FormatGuid(f.subtype, subtype, 48);
    wchar_t buf[448];
    swprintf_s(buf,
               L"%s kind=%s tag=0x%04X subtype=%s container=%u validBits=%u channels=%u rate=%u supported=%d seen=%ld suppressed=%ld",
               label, KindName(f.kind), f.formatTag, subtype,
               f.containerBytes, f.validBits, f.channels, f.rate,
               f.supported ? 1 : 0, seen, suppressed);
    LogLine(buf);
}

// Float decode/encode for the absorption path: front L/R are decoded
// to float for the ring, and the endpoint output is written back in
// the locked format while the absorb fade is moving. Integer encode
// clips to the valid range. Decode scales by 2^(bits-1), so
// full-scale negative is exactly -1.0. Settled passthrough never goes
// through here (memcpy, bit-exact).
static float DecodeSample(const BYTE* src, SampleKind kind, size_t index) {
    switch (kind) {
        case SampleKind::Float32: {
            float v;
            memcpy(&v, src + index * 4, 4);
            return v;
        }
        case SampleKind::Pcm16: {
            int16_t v;
            memcpy(&v, src + index * 2, 2);
            return (float)v / 32768.0f;
        }
        case SampleKind::Pcm24Packed: {
            const BYTE* q = src + index * 3;
            int32_t v = (int32_t)((uint32_t)q[0] | ((uint32_t)q[1] << 8) |
                                  ((uint32_t)q[2] << 16));
            if (v & 0x800000) v |= ~0xFFFFFF;
            return (float)v / 8388608.0f;
        }
        case SampleKind::Pcm24In32: {
            int32_t v32;
            memcpy(&v32, src + index * 4, 4);
            return (float)(v32 >> 8) / 8388608.0f;
        }
        case SampleKind::Pcm32: {
            int32_t v;
            memcpy(&v, src + index * 4, 4);
            return (float)((double)v / 2147483648.0);
        }
        default:
            return 0.0f;
    }
}

static int32_t FloatToClippedInt(float value, double scale, int32_t lo,
                                 int32_t hi) {
    if (!std::isfinite(value)) return 0;  // NaN/Inf input must not encode
    double x = (double)value * scale;
    if (x < (double)lo) x = (double)lo;
    if (x > (double)hi) x = (double)hi;
    double rounded = x >= 0.0 ? x + 0.5 : x - 0.5;
    if (rounded > (double)hi) rounded = (double)hi;
    if (rounded < (double)lo) rounded = (double)lo;
    return (int32_t)rounded;
}

static void EncodeSample(BYTE* dst, SampleKind kind, size_t index,
                         float value) {
    switch (kind) {
        case SampleKind::Float32:
            memcpy(dst + index * 4, &value, 4);
            break;
        case SampleKind::Pcm16: {
            int16_t r = (int16_t)FloatToClippedInt(value, 32768.0, -32768,
                                                   32767);
            memcpy(dst + index * 2, &r, 2);
            break;
        }
        case SampleKind::Pcm24Packed: {
            int32_t r = FloatToClippedInt(value, 8388608.0, -8388608, 8388607);
            BYTE* q = dst + index * 3;
            q[0] = (BYTE)(r & 0xFF);
            q[1] = (BYTE)((r >> 8) & 0xFF);
            q[2] = (BYTE)((r >> 16) & 0xFF);
            break;
        }
        case SampleKind::Pcm24In32: {
            int32_t r = FloatToClippedInt(value, 8388608.0, -8388608,
                                          8388607) << 8;
            memcpy(dst + index * 4, &r, 4);
            break;
        }
        case SampleKind::Pcm32: {
            int32_t r = FloatToClippedInt(value, 2147483648.0, INT32_MIN,
                                          INT32_MAX);
            memcpy(dst + index * 4, &r, 4);
            break;
        }
        default:
            break;
    }
}

class RenderApo final : public IAudioProcessingObject,
                       public IAudioProcessingObjectRT,
                       public IAudioProcessingObjectConfiguration,
                       public IAudioSystemEffects2 {
public:
    // outer != nullptr: aggregated into the audio engine's controlling
    // unknown (audiodg does this; v0.1.7 log: CreateInstance riid=
    // IID_IUnknown aggregation=1 -> CLASS_E_NOAGGREGATION, stream passed
    // unprocessed). outer is NOT AddRef'd here: the aggregator holds a
    // reference on our non-delegating unknown, and that reference keeps
    // us alive; AddRef'ing outer from the inner object would create a
    // reference cycle and leak both objects.
    explicit RenderApo(IUnknown* outer = nullptr)
        : outer_(outer), producer_(NextClaimId()) {
        g_objectCount.fetch_add(1);
    }
    ~RenderApo() {
        producer_.ReleaseClaim(shared_);
        RenderApoSharedClose(sharedMapping_);
        g_objectCount.fetch_sub(1);
    }

    // --- Non-delegating IUnknown (inner identity) -----------------------
    // Handed to the aggregator by CreateInstance. Its QueryInterface
    // serves our own interfaces; its AddRef/Release own the inner
    // refcount. It must be a distinct vtable from the delegating
    // IUnknown below, otherwise the aggregator's Release on it would
    // delegate back into itself.
    HRESULT NonDelegatingQueryInterface(REFIID riid, void** ppv) {
        if (!ppv) {
            LogQueryInterfaceFailure(L"RenderApo QI FAIL", riid, E_POINTER);
            return E_POINTER;
        }
        *ppv = nullptr;
        if (IsEqualIID(riid, IID_IUnknown))
            // Identity: aggregated -> the non-delegating unknown (the
            // aggregator's handle on us); standalone -> keep the
            // pre-v0.1.8 identity (the IAudioProcessingObject view).
            *ppv = outer_ ? static_cast<IUnknown*>(&nonDelegatingUnknown_)
                          : static_cast<IUnknown*>(
                                static_cast<IAudioProcessingObject*>(this));
        else if (IsEqualIID(riid, __uuidof(IAudioProcessingObject)))
            *ppv = static_cast<IAudioProcessingObject*>(this);
        else if (IsEqualIID(riid, __uuidof(IAudioProcessingObjectRT)))
            *ppv = static_cast<IAudioProcessingObjectRT*>(this);
        else if (IsEqualIID(riid, __uuidof(IAudioProcessingObjectConfiguration)))
            *ppv = static_cast<IAudioProcessingObjectConfiguration*>(this);
        else if (IsEqualIID(riid, __uuidof(IAudioSystemEffects2)))
            *ppv = static_cast<IAudioSystemEffects2*>(this);
        else if (IsEqualIID(riid, __uuidof(IAudioSystemEffects)))
            *ppv = static_cast<IAudioSystemEffects*>(this);
        else {
            LogQueryInterfaceFailure(L"RenderApo QI FAIL", riid, E_NOINTERFACE);
            return E_NOINTERFACE;
        }
        // AddRef through the returned pointer: the non-delegating unknown
        // bumps the inner count; an APO interface bumps the controlling
        // unknown (delegating AddRef), which is what keeps the aggregate
        // alive while a client holds one of our interfaces.
        static_cast<IUnknown*>(*ppv)->AddRef();
        return S_OK;
    }
    ULONG NonDelegatingAddRef() { return (ULONG)ref_.fetch_add(1) + 1; }
    ULONG NonDelegatingRelease() {
        long r = ref_.fetch_sub(1) - 1;
        if (r == 0) delete this;
        return (ULONG)(r < 0 ? 0 : r);
    }

    // --- Delegating IUnknown (the APO interfaces' identity) -------------
    // When aggregated, identity/refcount belong to the controlling
    // unknown; when standalone, this is just the non-delegating path.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (outer_) return outer_->QueryInterface(riid, ppv);
        return NonDelegatingQueryInterface(riid, ppv);
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        if (outer_) return outer_->AddRef();
        return NonDelegatingAddRef();
    }
    ULONG STDMETHODCALLTYPE Release() override {
        if (outer_) return outer_->Release();
        return NonDelegatingRelease();
    }

    // IAudioSystemEffects2 (IAudioSystemEffects itself is a marker interface).
    // The caller owns the returned array and frees it with CoTaskMemFree.
    // The Event handle is not retained: our effect list never changes, so
    // there is nothing to signal.
    HRESULT STDMETHODCALLTYPE GetEffectsList(LPGUID* ppEffectsIds, UINT32* pcEffects,
                                             HANDLE /*Event*/) override {
        if (!ppEffectsIds || !pcEffects) {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"GetEffectsList", nullptr, nullptr,
                                   E_POINTER, true, 0, seen, suppressed)) {
                wchar_t buf[192];
                swprintf_s(buf, L"GetEffectsList v0.64.10 hr=0x%08lX seen=%ld suppressed=%ld",
                           (unsigned long)E_POINTER, seen, suppressed);
                LogLine(buf);
            }
            return E_POINTER;
        }
        *ppEffectsIds = nullptr;
        *pcEffects = 0;
        auto* ids = (GUID*)CoTaskMemAlloc(sizeof(GUID));
        if (!ids) {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"GetEffectsList", nullptr, nullptr,
                                   E_OUTOFMEMORY, true, 0, seen, suppressed)) {
                wchar_t buf[192];
                swprintf_s(buf, L"GetEffectsList v0.64.10 hr=0x%08lX seen=%ld suppressed=%ld",
                           (unsigned long)E_OUTOFMEMORY, seen, suppressed);
                LogLine(buf);
            }
            return E_OUTOFMEMORY;
        }
        ids[0] = kEffectId;
        *ppEffectsIds = ids;
        *pcEffects = 1;
        {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"GetEffectsList", nullptr, nullptr,
                                   S_OK, true, 1, seen, suppressed)) {
                wchar_t buf[192];
                swprintf_s(buf, L"GetEffectsList v0.64.10 hr=0x%08lX effects=1 seen=%ld suppressed=%ld",
                           (unsigned long)S_OK, seen, suppressed);
                LogLine(buf);
            }
        }
        return S_OK;
    }

    // IAudioProcessingObject
    HRESULT STDMETHODCALLTYPE Reset() override {
        producer_.ResetState();
        fadeGain_ = 1.0f;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLatency(HNSTIME* pTime) override {
        if (!pTime) return E_POINTER;
        // Absorption adds no delay on the endpoint path itself; the
        // ring/feed backlog is TVVSM-side latency, shown there. It is
        // not declared here (that would make the engine
        // delay-compensate the endpoint).
        *pTime = 0;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetRegistrationProperties(APO_REG_PROPERTIES** ppRegProps) override {
        {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"GetRegistrationProperties entry", nullptr,
                                   nullptr, 0, false, ppRegProps ? 0 : 1,
                                   seen, suppressed)) {
                wchar_t buf[224];
                swprintf_s(buf,
                           L"GetRegistrationProperties entry v0.64.10 ppRegProps=%s seen=%ld suppressed=%ld",
                           ppRegProps ? L"present" : L"null", seen, suppressed);
                LogLine(buf);
            }
        }
        if (!ppRegProps) {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"GetRegistrationProperties result", nullptr,
                                   nullptr, E_POINTER, true, 0, seen, suppressed)) {
                wchar_t buf[224];
                swprintf_s(buf,
                           L"GetRegistrationProperties result v0.64.10 hr=0x%08lX seen=%ld suppressed=%ld",
                           (unsigned long)E_POINTER, seen, suppressed);
                LogLine(buf);
            }
            return E_POINTER;
        }
        *ppRegProps = nullptr;
        // iidAPOInterfaceList[1] is already inside the struct; allocate room
        // for the second and third interface IIDs.
        auto* p = (APO_REG_PROPERTIES*)CoTaskMemAlloc(sizeof(APO_REG_PROPERTIES) + 2 * sizeof(IID));
        if (!p) {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"GetRegistrationProperties result", nullptr,
                                   nullptr, E_OUTOFMEMORY, true, 0, seen, suppressed)) {
                wchar_t buf[224];
                swprintf_s(buf,
                           L"GetRegistrationProperties result v0.64.10 hr=0x%08lX seen=%ld suppressed=%ld",
                           (unsigned long)E_OUTOFMEMORY, seen, suppressed);
                LogLine(buf);
            }
            return E_OUTOFMEMORY;
        }
        memset(p, 0, sizeof(APO_REG_PROPERTIES) + 2 * sizeof(IID));
        p->clsid = CLSID_RenderApo;
        p->Flags = (APO_FLAG)(APO_FLAG_INPLACE | APO_FLAG_SAMPLESPERFRAME_MUST_MATCH |
                              APO_FLAG_FRAMESPERSECOND_MUST_MATCH | APO_FLAG_BITSPERSAMPLE_MUST_MATCH);
        wcsncpy_s(p->szFriendlyName, kFriendlyName, _TRUNCATE);
        wcsncpy_s(p->szCopyrightInfo, L"tami (prototype)", _TRUNCATE);
        p->u32MajorVersion = 1;
        p->u32MinorVersion = 0;
        p->u32MinInputConnections = 1;
        p->u32MaxInputConnections = 1;
        p->u32MinOutputConnections = 1;
        p->u32MaxOutputConnections = 1;
        p->u32MaxInstances = 0xFFFFFFFFu;
        p->u32NumAPOInterfaces = 3;
        p->iidAPOInterfaceList[0] = __uuidof(IAudioProcessingObject);
        p->iidAPOInterfaceList[1] = __uuidof(IAudioSystemEffects);
        p->iidAPOInterfaceList[2] = __uuidof(IAudioSystemEffects2);
        *ppRegProps = p;
        {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"GetRegistrationProperties result", nullptr,
                                   nullptr, S_OK, true,
                                   ((unsigned long long)p->Flags << 32) |
                                       p->u32NumAPOInterfaces,
                                   seen, suppressed)) {
                wchar_t buf[256];
                swprintf_s(buf,
                           L"GetRegistrationProperties result v0.64.10 hr=0x%08lX flags=%lu ver=%lu.%lu ifaces=%lu seen=%ld suppressed=%ld",
                           (unsigned long)S_OK, (unsigned long)p->Flags,
                           (unsigned long)p->u32MajorVersion,
                           (unsigned long)p->u32MinorVersion,
                           (unsigned long)p->u32NumAPOInterfaces,
                           seen, suppressed);
                LogLine(buf);
            }
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Initialize(UINT32 cbDataSize, BYTE* pbyData) override {
        // With IAudioSystemEffects2 the engine passes APOInitSystemEffects2.
        // Only read the mode/discovery fields when both the caller's size and
        // the struct's own cbSize cover the whole v2 struct; a v1
        // APOInitSystemEffects (no mode fields) or anything smaller is only
        // logged by size, never read past what was handed over.
        wchar_t buf[512];
        if (pbyData && cbDataSize >= sizeof(APOInitSystemEffects2)) {
            auto* init = reinterpret_cast<const APOInitSystemEffects2*>(pbyData);
            if (init->APOInit.cbSize >= sizeof(APOInitSystemEffects2)) {
                wchar_t mode[48];
                FormatGuid(init->AudioProcessingMode, mode, 48);
                swprintf_s(buf,
                           L"Initialize v0.64.10 cbDataSize=%u cbSize=%u mode=%s %s discoveryOnly=%d",
                           cbDataSize, init->APOInit.cbSize, mode,
                           ModeName(init->AudioProcessingMode),
                           init->InitializeForDiscoveryOnly ? 1 : 0);
            } else {
                swprintf_s(buf,
                           L"Initialize v0.64.10 cbDataSize=%u cbSize=%u (cbSize smaller than APOInitSystemEffects2; mode not read)",
                           cbDataSize, init->APOInit.cbSize);
            }
        } else if (pbyData && cbDataSize >= sizeof(APOInitBaseStruct)) {
            auto* base = reinterpret_cast<const APOInitBaseStruct*>(pbyData);
            swprintf_s(buf,
                       L"Initialize v0.64.10 cbDataSize=%u cbSize=%u (no mode fields; APOInitSystemEffects v1 or smaller)",
                       cbDataSize, base->cbSize);
        } else {
            swprintf_s(buf, L"Initialize v0.64.10 cbDataSize=%u pbyData=%s",
                       cbDataSize, pbyData ? L"present" : L"null");
        }
        LogLine(buf);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE IsInputFormatSupported(IAudioMediaType* pOppositeFormat,
                                                     IAudioMediaType* pRequestedInputFormat,
                                                     IAudioMediaType** ppSupportedInputFormat) override {
        return CheckFormat(L"IsInputFormatSupported", pOppositeFormat,
                           pRequestedInputFormat, ppSupportedInputFormat);
    }
    HRESULT STDMETHODCALLTYPE IsOutputFormatSupported(IAudioMediaType* pOppositeFormat,
                                                      IAudioMediaType* pRequestedOutputFormat,
                                                      IAudioMediaType** ppSupportedOutputFormat) override {
        return CheckFormat(L"IsOutputFormatSupported", pOppositeFormat,
                           pRequestedOutputFormat, ppSupportedOutputFormat);
    }
    HRESULT STDMETHODCALLTYPE GetInputChannelCount(UINT32* pChannelCount) override {
        if (!pChannelCount) return E_POINTER;
        *pChannelCount = locked_.load() ? format_.channels : 0;
        return S_OK;
    }

    // IAudioProcessingObjectConfiguration
    HRESULT STDMETHODCALLTYPE LockForProcess(
        UINT32 u32NumInputConnections, APO_CONNECTION_DESCRIPTOR** ppInputConnections,
        UINT32 u32NumOutputConnections, APO_CONNECTION_DESCRIPTOR** ppOutputConnections) override {
        if (u32NumInputConnections != 1 || u32NumOutputConnections != 1 ||
            !ppInputConnections || !ppOutputConnections ||
            !ppInputConnections[0] || !ppOutputConnections[0])
            return E_INVALIDARG;
        FormatInfo in = ParseFormat(ppInputConnections[0]->pFormat);
        FormatInfo out = ParseFormat(ppOutputConnections[0]->pFormat);
        if (!in.supported || !out.supported || !SameFormat(in, out)) {
            LogFormat(L"LockForProcess REJECT input", in);
            LogFormat(L"LockForProcess REJECT output", out);
            return APOERR_FORMAT_NOT_SUPPORTED;
        }
        format_ = in;
        framesProcessed_.store(0);
        producer_.ResetState();
        producer_.ResetCounters();
        fadeGain_ = 1.0f;
        // Shared-memory ring: open or create here, never in
        // APOProcess. Any failure leaves shared_ null and the stream
        // is pure passthrough (fail-safe). Any endpoint rate is
        // accepted; the producer resamples to 48 kHz for the ring.
        RenderApoSharedClose(sharedMapping_);
        shared_ = nullptr;
        wchar_t sharedText[320];
        if (RenderApoSharedCreateOrOpen(sharedMapping_)) {
            if (sharedMapping_.created)
                RenderApoSharedInitialize(sharedMapping_.view);
            shared_ = sharedMapping_.view;
            if (RenderApoSharedIsReady(shared_)) {
                swprintf_s(sharedText,
                           L"shared=ready (%s) receiverEnabled=%u receiverPid=%u writePos=%llu claimId=%u",
                           sharedMapping_.created ? L"created" : L"existing",
                           shared_->receiverEnabled.load(std::memory_order_acquire),
                           shared_->receiverPid.load(std::memory_order_acquire),
                           (unsigned long long)shared_->writePos.load(
                               std::memory_order_acquire),
                           shared_->writerClaimId.load(std::memory_order_acquire));
            } else {
                // Existing mapping whose creator has not published the
                // magic yet (or a layout mismatch): keep the mapping;
                // APOProcess checks readiness per buffer and stays in
                // passthrough until it matches.
                swprintf_s(sharedText,
                           L"shared=present-not-ready (%s) magic=0x%08X version=%u rate=%u channels=%u",
                           sharedMapping_.created ? L"created" : L"existing",
                           shared_->magic.load(std::memory_order_acquire),
                           shared_->version, shared_->sampleRate,
                           shared_->channels);
            }
        } else {
            swprintf_s(sharedText,
                       L"shared=FAILED error=%lu (passthrough only)",
                       sharedMapping_.error);
        }
        locked_.store(true);
        wchar_t buf[640];
        swprintf_s(buf, L"LockForProcess v0.64.10 kind=%s tag=0x%04X container=%u validBits=%u channels=%u rate=%u maxFrames=%u %s",
                   KindName(in.kind), in.formatTag, in.containerBytes, in.validBits,
                   in.channels, in.rate,
                   ppInputConnections[0]->u32MaxFrameCount,
                   sharedText);
        LogLine(buf);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UnlockForProcess() override {
        locked_.store(false);
        // Absorption was counted in atomics during APOProcess (no I/O
        // there); report it here, release the writer claim so another
        // instance can take over immediately, then release the mapping.
        wchar_t buf[512];
        swprintf_s(buf,
                   L"UnlockForProcess framesProcessed=%llu absorbedBuffers=%llu passthroughBuffers=%llu ownerBuffers=%llu nonOwnerBuffers=%llu writtenFrames=%llu claimSteals=%llu",
                   (unsigned long long)framesProcessed_.load(),
                   (unsigned long long)producer_.absorbedBuffers(),
                   (unsigned long long)producer_.passthroughBuffers(),
                   (unsigned long long)producer_.ownerBuffers(),
                   (unsigned long long)producer_.nonOwnerBuffers(),
                   (unsigned long long)producer_.writtenFrames(),
                   (unsigned long long)producer_.claimSteals());
        LogLine(buf);
        producer_.ReleaseClaim(shared_);
        shared_ = nullptr;
        RenderApoSharedClose(sharedMapping_);
        producer_.ResetState();
        fadeGain_ = 1.0f;
        return S_OK;
    }

    // IAudioProcessingObjectRT (real-time: no allocation / I/O / blocking)
    void STDMETHODCALLTYPE APOProcess(UINT32 u32NumInputConnections,
                                      APO_CONNECTION_PROPERTY** ppInputConnections,
                                      UINT32 u32NumOutputConnections,
                                      APO_CONNECTION_PROPERTY** ppOutputConnections) override {
        // Even on bad input, leave the output in a defined silent state.
        if (u32NumOutputConnections >= 1 && ppOutputConnections && ppOutputConnections[0]) {
            ppOutputConnections[0]->u32ValidFrameCount = 0;
            ppOutputConnections[0]->u32BufferFlags = BUFFER_SILENT;
        }
        if (u32NumInputConnections != 1 || u32NumOutputConnections != 1 ||
            !ppInputConnections || !ppOutputConnections ||
            !ppInputConnections[0] || !ppOutputConnections[0] || !locked_.load(std::memory_order_relaxed))
            return;
        APO_CONNECTION_PROPERTY* in = ppInputConnections[0];
        APO_CONNECTION_PROPERTY* out = ppOutputConnections[0];
        out->u32ValidFrameCount = in->u32ValidFrameCount;
        const BYTE* src = reinterpret_cast<const BYTE*>(in->pBuffer);
        BYTE* dst = reinterpret_cast<BYTE*>(out->pBuffer);
        const UINT32 frames = in->u32ValidFrameCount;
        if (frames == 0 || !dst) {
            out->u32BufferFlags = BUFFER_SILENT;
            return;
        }
        const bool inputValid =
            in->u32BufferFlags == BUFFER_VALID && src != nullptr;
        // Absorption decision for this buffer: receiver (TVVSM) alive
        // -> silence the endpoint and write front L/R to the ring
        // (claim owner only; other instances silence without writing).
        // Receiver dead/absent -> passthrough (fail-safe). A
        // BUFFER_SILENT input still writes zeros to the ring while
        // absorbing, so timing is preserved across quiet passages.
        const bool absorb = shared_ != nullptr &&
            producer_.BeginBuffer(shared_, GetTickCount64(), format_.rate);
        const UINT32 channels = format_.channels;  // 1..32 (ParseFormat)
        const size_t frameBytes = (size_t)channels * format_.containerBytes;
        // Endpoint gain fades over 128 frames between passthrough (1)
        // and absorbed silence (0), so starting/stopping absorption
        // does not click even if the endpoint turns out to be audible.
        const float fadeTarget = absorb ? 0.0f : 1.0f;
        const float fadeStep = 1.0f / 128.0f;
        for (UINT32 frame = 0; frame < frames; ++frame) {
            float left = 0.0f, right = 0.0f;
            if (inputValid) {
                left = DecodeSample(src, format_.kind,
                                    (size_t)frame * channels);
                right = channels > 1
                    ? DecodeSample(src, format_.kind,
                                   (size_t)frame * channels + 1)
                    : left;  // mono endpoint: duplicate to L/R
            }
            // Ring write (owner+absorbing) or prev-frame tracking.
            // Channels beyond front L/R are not transferred.
            producer_.ProcessFrame(shared_, left, right, format_.rate);
            if (fadeGain_ < fadeTarget) {
                fadeGain_ += fadeStep;
                if (fadeGain_ > fadeTarget) fadeGain_ = fadeTarget;
            } else if (fadeGain_ > fadeTarget) {
                fadeGain_ -= fadeStep;
                if (fadeGain_ < fadeTarget) fadeGain_ = fadeTarget;
            }
            BYTE* dstFrame = dst + (size_t)frame * frameBytes;
            if (fadeGain_ == 0.0f || !inputValid) {
                memset(dstFrame, 0, frameBytes);
            } else if (fadeGain_ == 1.0f) {
                // Settled passthrough: bit-exact copy (in-place safe).
                const BYTE* srcFrame = src + (size_t)frame * frameBytes;
                if (dstFrame != srcFrame)
                    memcpy(dstFrame, srcFrame, frameBytes);
            } else {
                // Fading: decode every channel before writing any of
                // it (in-place src == dst stays safe).
                float input[32] = {};
                for (UINT32 ch = 0; ch < channels; ++ch)
                    input[ch] = DecodeSample(src, format_.kind,
                                             (size_t)frame * channels + ch);
                for (UINT32 ch = 0; ch < channels; ++ch)
                    EncodeSample(dst, format_.kind,
                                 (size_t)frame * channels + ch,
                                 input[ch] * fadeGain_);
            }
        }
        producer_.Publish(shared_);
        out->u32BufferFlags =
            (absorb || fadeGain_ < 1.0f || inputValid) ? BUFFER_VALID
                                                       : BUFFER_SILENT;
        framesProcessed_.fetch_add(frames, std::memory_order_relaxed);
    }
    UINT32 STDMETHODCALLTYPE CalcInputFrames(UINT32 u32OutputFrameCount) override {
        return u32OutputFrameCount;
    }
    UINT32 STDMETHODCALLTYPE CalcOutputFrames(UINT32 u32InputFrameCount) override {
        return u32InputFrameCount;
    }

private:
    HRESULT CheckFormat(const wchar_t* direction, IAudioMediaType* opposite,
                        IAudioMediaType* requested,
                        IAudioMediaType** ppSupported) {
        FormatInfo req = ParseFormat(requested); // nullptr -> unsupported/zero
        FormatInfo opp;
        const bool hasOpposite = opposite != nullptr;
        if (hasOpposite) opp = ParseFormat(opposite);
        const unsigned long long signature =
            FormatSignature(req) ^
            (hasOpposite ? FormatSignature(opp) * 1099511628211ull : 0ull) ^
            (requested ? 0ull : 0x100000001b3ull) ^
            (ppSupported ? 0ull : 0x200000001b3ull);
        wchar_t entryTag[64], resultTag[64];
        swprintf_s(entryTag, L"%s entry", direction);
        swprintf_s(resultTag, L"%s result", direction);
        {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(entryTag, nullptr, nullptr, 0, false,
                                   signature, seen, suppressed)) {
                wchar_t oppText[96];
                if (hasOpposite)
                    swprintf_s(oppText, L"%s/%uch/%uHz/c%u/v%u",
                               KindName(opp.kind), opp.channels, opp.rate,
                               opp.containerBytes, opp.validBits);
                else
                    swprintf_s(oppText, L"null");
                wchar_t buf[384];
                swprintf_s(buf,
                           L"%s entry v0.64.10 req=%s/%uch/%uHz/c%u/v%u tag=0x%04X opp=%s ppSupported=%s seen=%ld suppressed=%ld",
                           direction, KindName(req.kind), req.channels, req.rate,
                           req.containerBytes, req.validBits, req.formatTag,
                           oppText, ppSupported ? L"present" : L"null",
                           seen, suppressed);
                LogLine(buf);
            }
        }
        HRESULT hr = S_OK;
        if (!requested) {
            hr = E_INVALIDARG;
        } else if (!req.supported) {
            // Logged so a format refusal (e.g. unexpected device format)
            // is visible in render-apo.log instead of looking like "never loaded".
            wchar_t label[96];
            swprintf_s(label, L"%s REJECT requested", direction);
            LogFormat(label, req);
            if (ppSupported) *ppSupported = nullptr;
            hr = APOERR_FORMAT_NOT_SUPPORTED;
        } else if (hasOpposite && (!opp.supported || !SameFormat(opp, req))) {
            wchar_t label[96];
            swprintf_s(label, L"%s REJECT opposite", direction);
            LogFormat(label, opp);
            swprintf_s(label, L"%s REJECT requested-vs-opposite", direction);
            LogFormat(label, req);
            if (ppSupported) *ppSupported = nullptr;
            hr = APOERR_FORMAT_NOT_SUPPORTED;
        } else if (ppSupported) {
            *ppSupported = requested;
            requested->AddRef();
        }
        {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(resultTag, nullptr, nullptr, hr, true,
                                   signature, seen, suppressed)) {
                wchar_t buf[320];
                swprintf_s(buf,
                           L"%s result v0.64.10 hr=0x%08lX req=%s/%uch/%uHz opp=%s seen=%ld suppressed=%ld",
                           direction, (unsigned long)hr, KindName(req.kind),
                           req.channels, req.rate,
                           hasOpposite ? KindName(opp.kind) : L"null",
                           seen, suppressed);
                LogLine(buf);
            }
        }
        return hr;
    }
    struct NonDelegatingUnknown final : public IUnknown {
        explicit NonDelegatingUnknown(RenderApo* self) : self_(self) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
            return self_->NonDelegatingQueryInterface(riid, ppv);
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return self_->NonDelegatingAddRef(); }
        ULONG STDMETHODCALLTYPE Release() override { return self_->NonDelegatingRelease(); }
        RenderApo* self_;
    };
    IUnknown* outer_;  // controlling unknown when aggregated; not owned
    NonDelegatingUnknown nonDelegatingUnknown_{this};
    std::atomic<long> ref_{1};
    std::atomic<unsigned long long> framesProcessed_{0};
    FormatInfo format_{};
    std::atomic<bool> locked_{false};
    // Shared-memory absorption. sharedMapping_/shared_ are set in
    // LockForProcess and cleared in UnlockForProcess; APOProcess only
    // reads shared_ and the producer state (no open/close in RT path).
    RenderApoSharedMapping sharedMapping_;
    RenderApoSharedMemory* shared_ = nullptr;
    RenderApoProducer producer_;
    float fadeGain_ = 1.0f;  // endpoint gain: 1=passthrough 0=absorbed
};

class ClassFactory final : public IClassFactory {
public:
    ClassFactory() { g_objectCount.fetch_add(1); }
    ~ClassFactory() { g_objectCount.fetch_sub(1); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
        if (!ppv) {
            LogQueryInterfaceFailure(L"ClassFactory QI FAIL", riid, E_POINTER);
            return E_POINTER;
        }
        if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
            *ppv = static_cast<IClassFactory*>(this);
            AddRef();
            return S_OK;
        }
        *ppv = nullptr;
        LogQueryInterfaceFailure(L"ClassFactory QI FAIL", riid, E_NOINTERFACE);
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return (ULONG)ref_.fetch_add(1) + 1; }
    ULONG STDMETHODCALLTYPE Release() override {
        long r = ref_.fetch_sub(1) - 1;
        if (r == 0) delete this;
        return (ULONG)(r < 0 ? 0 : r);
    }
    HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppv) override {
        const unsigned long long extra =
            (pUnkOuter ? 1ull : 0ull) | (ppv ? 0ull : 2ull);
        {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"CreateInstance entry", &riid, nullptr, 0,
                                   false, extra, seen, suppressed)) {
                wchar_t guid[48];
                FormatGuid(riid, guid, 48);
                wchar_t buf[320];
                swprintf_s(buf,
                           L"CreateInstance entry v0.64.10 riid=%s name=%s aggregation=%d ppv=%s seen=%ld suppressed=%ld",
                           guid, KnownIidName(riid), pUnkOuter ? 1 : 0,
                           ppv ? L"present" : L"null", seen, suppressed);
                LogLine(buf);
            }
        }
        HRESULT hr;
        if (!ppv) {
            hr = E_POINTER;
        } else if (pUnkOuter && !IsEqualIID(riid, IID_IUnknown)) {
            // COM aggregation contract: the aggregator must ask for the
            // inner non-delegating IUnknown first, then QueryInterface it
            // for the APO interfaces. (audiodg asks IID_IUnknown; see the
            // microphone APO v0.1.7 log.)
            *ppv = nullptr;
            hr = CLASS_E_NOAGGREGATION;
        } else {
            auto* obj = new (std::nothrow) RenderApo(pUnkOuter);
            if (!obj) {
                *ppv = nullptr;
                hr = E_OUTOFMEMORY;
            } else if (pUnkOuter) {
                hr = obj->NonDelegatingQueryInterface(riid, ppv);
                obj->NonDelegatingRelease();  // drop the creation reference
            } else {
                hr = obj->QueryInterface(riid, ppv);
                obj->NonDelegatingRelease();  // drop the creation reference
            }
        }
        {
            long seen = 0, suppressed = 0;
            if (ClaimSuppressedLog(L"CreateInstance result", &riid, nullptr, hr,
                                   true, extra, seen, suppressed)) {
                wchar_t guid[48];
                FormatGuid(riid, guid, 48);
                wchar_t buf[320];
                swprintf_s(buf,
                           L"CreateInstance result v0.64.10 hr=0x%08lX riid=%s name=%s aggregation=%d seen=%ld suppressed=%ld",
                           (unsigned long)hr, guid, KnownIidName(riid),
                           pUnkOuter ? 1 : 0, seen, suppressed);
                LogLine(buf);
            }
        }
        return hr;
    }
    HRESULT STDMETHODCALLTYPE LockServer(BOOL fLock) override {
        if (fLock) g_lockCount.fetch_add(1);
        else if (g_lockCount.load() > 0) g_lockCount.fetch_sub(1);
        return S_OK;
    }
private:
    std::atomic<long> ref_{1};
};

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = hinst;
        DisableThreadLibraryCalls(hinst);
    }
    return TRUE;
}

extern "C" HRESULT WINAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, void** ppv) {
    // Logged (outside DllMain / loader lock) so "DLL was loaded at all" is
    // distinguishable from "graph never adopted the APO" in render-apo.log.
    // v0.1.7 also records the requested riid and the returned hr: in the
    // v0.1.6 retry loop this was the last visible step, so whether the
    // engine asked for IClassFactory (and got it) or something else is
    // the first thing to establish.
    const bool ourClsid = IsEqualCLSID(rclsid, CLSID_RenderApo) != FALSE;
    const unsigned long long extra =
        (ourClsid ? 1ull : 0ull) | (ppv ? 0ull : 2ull);
    {
        long seen = 0, suppressed = 0;
        if (ClaimSuppressedLog(L"DllGetClassObject entry", &riid, &rclsid, 0,
                               false, extra, seen, suppressed)) {
            wchar_t riidText[48], clsidText[48];
            FormatGuid(riid, riidText, 48);
            FormatGuid(rclsid, clsidText, 48);
            wchar_t buf[384];
            swprintf_s(buf,
                       L"DllGetClassObject entry v0.64.10 riid=%s name=%s rclsid=%s ourClsid=%d ppv=%s seen=%ld suppressed=%ld",
                       riidText, KnownIidName(riid), clsidText,
                       ourClsid ? 1 : 0, ppv ? L"present" : L"null",
                       seen, suppressed);
            LogLine(buf);
        }
    }
    HRESULT hr;
    if (!ourClsid) {
        hr = CLASS_E_CLASSNOTAVAILABLE;
    } else {
        auto* factory = new (std::nothrow) ClassFactory();
        if (!factory) {
            hr = E_OUTOFMEMORY;
        } else {
            hr = factory->QueryInterface(riid, ppv);
            factory->Release();
        }
    }
    {
        long seen = 0, suppressed = 0;
        if (ClaimSuppressedLog(L"DllGetClassObject result", &riid, &rclsid, hr,
                               true, extra, seen, suppressed)) {
            wchar_t riidText[48];
            FormatGuid(riid, riidText, 48);
            wchar_t buf[320];
            swprintf_s(buf,
                       L"DllGetClassObject result v0.64.10 hr=0x%08lX riid=%s name=%s ourClsid=%d seen=%ld suppressed=%ld",
                       (unsigned long)hr, riidText, KnownIidName(riid),
                       ourClsid ? 1 : 0, seen, suppressed);
            LogLine(buf);
        }
    }
    return hr;
}

extern "C" HRESULT WINAPI DllCanUnloadNow() {
    return (g_objectCount.load() == 0 && g_lockCount.load() == 0) ? S_OK : S_FALSE;
}

// COM + AudioEngine registration only. Endpoint attachment and
// DisableProtectedAudioDG are handled by RenderApoInstaller.h (with
// backup/restore). Keep in sync with writeRegistration() there.
static bool SetRegString(HKEY root, const wchar_t* sub, const wchar_t* name, const wchar_t* value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, sub, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    LSTATUS s = RegSetValueExW(key, name, 0, REG_SZ, (const BYTE*)value,
                               (DWORD)(wcslen(value) + 1) * sizeof(wchar_t));
    RegCloseKey(key);
    return s == ERROR_SUCCESS;
}
static bool SetRegDword(HKEY root, const wchar_t* sub, const wchar_t* name, DWORD value) {
    HKEY key = nullptr;
    if (RegCreateKeyExW(root, sub, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS)
        return false;
    LSTATUS s = RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE*)&value, sizeof(value));
    RegCloseKey(key);
    return s == ERROR_SUCCESS;
}

extern "C" HRESULT WINAPI DllRegisterServer() {
    wchar_t path[MAX_PATH];
    DWORD pathLen = GetModuleFileNameW(g_module, path, MAX_PATH);
    if (pathLen == 0 || pathLen >= MAX_PATH) return E_FAIL;
    wchar_t clsidKey[256], inprocKey[256], apoKey[256];
    swprintf_s(clsidKey, L"SOFTWARE\\Classes\\CLSID\\%s", kClsidText);
    swprintf_s(inprocKey, L"SOFTWARE\\Classes\\CLSID\\%s\\InprocServer32", kClsidText);
    swprintf_s(apoKey, L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\%s", kClsidText);
    bool ok = SetRegString(HKEY_LOCAL_MACHINE, clsidKey, nullptr, kFriendlyName) &&
              SetRegString(HKEY_LOCAL_MACHINE, inprocKey, nullptr, path) &&
              SetRegString(HKEY_LOCAL_MACHINE, inprocKey, L"ThreadingModel", L"Both") &&
              SetRegString(HKEY_LOCAL_MACHINE, apoKey, L"FriendlyName", kFriendlyName) &&
              SetRegString(HKEY_LOCAL_MACHINE, apoKey, L"Copyright", L"tami (prototype)") &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"MajorVersion", 1) &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"MinorVersion", 0) &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"Flags", 15) &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"MinInputConnections", 1) &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"MaxInputConnections", 1) &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"MinOutputConnections", 1) &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"MaxOutputConnections", 1) &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"MaxInstances", 0xFFFFFFFFu) &&
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"NumAPOInterfaces", 3) &&
              // IID_IAudioProcessingObject (must be APOInterface0)
              SetRegString(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface0",
                           L"{FD7F2B29-24D0-4B5C-B177-592C39F9CA10}") &&
              // IID_IAudioSystemEffects
              SetRegString(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface1",
                           L"{5FA00F27-ADD6-499A-8A9D-6B98521FA75B}") &&
              // IID_IAudioSystemEffects2
              SetRegString(HKEY_LOCAL_MACHINE, apoKey, L"APOInterface2",
                           L"{BAFE99D2-7436-44CE-9E0E-4D89AFBFFF56}");
    return ok ? S_OK : E_FAIL;
}

extern "C" HRESULT WINAPI DllUnregisterServer() {
    wchar_t clsidKey[256], apoKey[256];
    swprintf_s(clsidKey, L"SOFTWARE\\Classes\\CLSID\\%s", kClsidText);
    swprintf_s(apoKey, L"SOFTWARE\\Classes\\AudioEngine\\AudioProcessingObjects\\%s", kClsidText);
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, apoKey);
    RegDeleteTreeW(HKEY_LOCAL_MACHINE, clsidKey);
    return S_OK;
}
