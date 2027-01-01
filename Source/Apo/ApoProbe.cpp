// ApoProbe v0.64.21 - capture APO (auto 44.1/48/96 kHz modes) (passthrough / gain / shared
// -memory replacement).
//
// v0.2.0 changes (shared-memory replacement; design in ApoShared.h):
//  LockForProcess opens or creates the Global shared-memory ring
//  (48000 frames, stereo float32, DACL for Authenticated Users /
//  Local Service / SYSTEM). While the mixer is enabled with a fresh
//  heartbeat and the APO format is 44.1/48/96 kHz (auto mode; the
//  48 kHz ring is windowed-sinc converted to the locked rate),
//  APOProcess replaces the microphone input with ring audio: per-
//  instance fractional read position, linear interpolation, read-speed
//  adjustment 1 +/- 0.5% toward a 960-frame (20 ms) backlog, 128-frame
//  crossfades on start/stop, underrun / heartbeat loss falls back to
//  passthrough. Gain applies to the replacement too (gain 0 silences
//  it). BUFFER_SILENT input still emits replacement audio. State
//  transitions are counted in atomics and logged at UnlockForProcess;
//  APOProcess itself does no allocation, locking, or I/O. Any shared-
//  memory failure at LockForProcess logs and leaves pure passthrough
//  (fail-safe; the v0.1.8 gain behaviour is unchanged).
//
// v0.1.8 changes (COM aggregation support; the v0.1.7 diagnosis found it):
//  On the test PC, v0.1.7 in the LFX slot only finally behaved like a
//  bystander: gain 1.0 audible, gain 0 ALSO audible (passthrough), and
//  apo.log showed audiodg calling CreateInstance with riid=IID_IUnknown
//  and a non-null pUnkOuter (aggregation=1), which v0.1.7 rejected with
//  CLASS_E_NOAGGREGATION (0x80040110). The audio engine aggregates APOs
//  into its own controlling unknown, so refusing aggregation means the
//  APO is never instantiated and the stream passes unprocessed.
//  v0.1.8 implements aggregation properly: a separate non-delegating
//  IUnknown (returned to the aggregator, owns the inner refcount), while
//  the APO interfaces' QueryInterface/AddRef/Release delegate to the
//  controlling (outer) unknown when aggregated. Non-aggregated creation
//  is unchanged.
// Loaded by audiodg.exe inside the Windows audio engine. Real-time rules:
// APOProcess must not allocate, lock, do file/registry I/O, or block.
//
// v0.1.4 changes (diagnosis of "SFX slot + gain 0 did not silence Discord,
// apo.log empty"):
//  - Implements IAudioSystemEffects2 (GetEffectsList) so the engine can
//    discover the effect; Initialize then receives APOInitSystemEffects2
//    (processing mode + discovery-only flag), which is logged.
//  - Accepts PCM integer formats (16-bit, 24-bit packed, 24-in-32, 32-bit)
//    in addition to float32, because an EFX-slot APO may be called with the
//    device format (e.g. ZG01 24-bit/48kHz) instead of float32. EFX is the
//    endpoint-specific always-on slot that raw streams still pass through,
//    while SFX/MFX are bypassed by raw-mode apps (hypothesis; see RESEARCH.md).
//  - More logging: CreateInstance, Initialize details, LockForProcess format.
//
// v0.1.7 changes (diagnosis only; audio behaviour unchanged):
//  v0.1.6 LFX+GFX on the test PC finally got the graph to attempt the APO
//  (repeated DllGetClassObject in apo.log) but no CreateInstance success /
//  Initialize / LockForProcess line followed, and the mic went silent at
//  gain 0 and stayed silent back at gain 1.0. Instantiation therefore
//  appears to fail before processing, but v0.1.6 logged neither the
//  requested riid nor any failure hr, so the failing step is unknown.
//  v0.1.7 logs, on non-real-time paths only: DllGetClassObject entry/result
//  (rclsid, riid, hr), ClassFactory/ApoProbe QueryInterface failures (riid),
//  CreateInstance entry (riid, aggregation) and result hr,
//  GetRegistrationProperties entry/result, and IsInput/IsOutputFormatSupported
//  entry/result (success included). Repeated identical lines are suppressed
//  (logged at seen=1,2,3,10,100,... with a suppressed count) so a retry
//  loop cannot flood apo.log or push the first evidence out of the tail.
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
#include "ApoShared.h"

// {3A9A749C-9BD2-4CCF-AC07-F222D7A37A4B}
static const CLSID CLSID_ApoProbe =
    {0x3a9a749c, 0x9bd2, 0x4ccf, {0xac, 0x07, 0xf2, 0x22, 0xd7, 0xa3, 0x7a, 0x4b}};
static const wchar_t* kClsidText = L"{3A9A749C-9BD2-4CCF-AC07-F222D7A37A4B}";
static const wchar_t* kFriendlyName = L"TVVSM APO (gain/shared)";
// Effect ID reported by IAudioSystemEffects2::GetEffectsList (own GUID,
// generated for this prototype; not a Microsoft AUDIO_EFFECT_TYPE_* value).
// {509E6891-9994-44EA-BC41-25CBB6B1F3C2}
static const GUID kEffectId =
    {0x509e6891, 0x9994, 0x44ea, {0xbc, 0x41, 0x25, 0xcb, 0xb6, 0xb1, 0xf3, 0xc2}};
static std::atomic<long> g_objectCount{0};
static std::atomic<long> g_lockCount{0};
static std::atomic<unsigned long long> g_diagClaimSeq{0};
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
    if (swprintf_s(path, L"%s\\LatencyProbeApoProbe\\apo.log", dir) < 0) return;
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
// Logging every retry would flood apo.log and push the first, most useful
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
    swprintf_s(buf, L"%s v0.2.0 hr=0x%08lX riid=%s name=%s seen=%ld suppressed=%ld",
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

// Gain is stored by ApoProbeTool as DWORD milli-gain (1000 = 1.00).
// Read only outside the real-time path; clamped to 0.00..2.00.
static float ReadGain() {
    DWORD milli = 1000, type = 0, size = sizeof(milli);
    LSTATUS s = RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\LatencyProbeApoProbe",
                             L"GainMilli", RRF_RT_REG_DWORD, &type, &milli, &size);
    if (s != ERROR_SUCCESS) return 1.0f;
    if (milli > 2000) milli = 2000;
    return (float)milli / 1000.0f;
}

// --- Format handling ---------------------------------------------------------
// Input and output must be the identical format (same kind / container /
// valid bits / channels / rate); APO_FLAG_*_MUST_MATCH says the same.
// SFX/MFX normally run float32; EFX may run the device format, so PCM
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

// Integer gain with clipping and round-to-nearest. `value` is already
// sign-extended to the valid-bit range; result stays inside [lo, hi].
static int32_t ApplyGainClipped(int32_t value, float gain, int32_t lo, int32_t hi) {
    double x = (double)value * (double)gain;
    if (x < (double)lo) x = (double)lo;
    if (x > (double)hi) x = (double)hi;
    double rounded = x >= 0.0 ? x + 0.5 : x - 0.5;
    // Clipping before rounding can push hi up by the +0.5; clamp again.
    if (rounded > (double)hi) rounded = (double)hi;
    if (rounded < (double)lo) rounded = (double)lo;
    return (int32_t)rounded;
}


// Float decode/encode for the shared-memory replacement path (v0.2.0),
// where input, ring audio, crossfade, and gain are mixed in float and
// written back in the locked format. Integer encode clips to the valid
// range; float32 encode is unclipped, matching the existing gain path.
// Decode scales by 2^(bits-1), so full-scale negative is exactly -1.0
// and encode( decode(v) ) round-trips every integer sample exactly
// (except pcm32 low bits, which float cannot represent; the pure
// passthrough path never goes through here, so gain-1.0 passthrough
// stays bit-exact via memcpy).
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

class ApoProbe final : public IAudioProcessingObject,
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
    explicit ApoProbe(IUnknown* outer = nullptr) : outer_(outer) {
        g_objectCount.fetch_add(1);
    }
    ~ApoProbe() {
        ApoSharedClose(sharedMapping_);
        ApoDiagClose(diagMapping_);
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
            LogQueryInterfaceFailure(L"ApoProbe QI FAIL", riid, E_POINTER);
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
            LogQueryInterfaceFailure(L"ApoProbe QI FAIL", riid, E_NOINTERFACE);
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
                swprintf_s(buf, L"GetEffectsList v0.2.0 hr=0x%08lX seen=%ld suppressed=%ld",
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
                swprintf_s(buf, L"GetEffectsList v0.2.0 hr=0x%08lX seen=%ld suppressed=%ld",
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
                swprintf_s(buf, L"GetEffectsList v0.2.0 hr=0x%08lX effects=1 seen=%ld suppressed=%ld",
                           (unsigned long)S_OK, seen, suppressed);
                LogLine(buf);
            }
        }
        return S_OK;
    }

    // IAudioProcessingObject
    HRESULT STDMETHODCALLTYPE Reset() override {
        consumer_.ResetState();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetLatency(HNSTIME* pTime) override {
        if (!pTime) return E_POINTER;
        // Passthrough/gain adds no delay. The v0.2.0 replacement path
        // holds a ~20 ms ring backlog, but that is sender-path latency,
        // not microphone-path delay, so it is not declared here (it
        // would make the engine delay-compensate the microphone).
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
                           L"GetRegistrationProperties entry v0.2.0 ppRegProps=%s seen=%ld suppressed=%ld",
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
                           L"GetRegistrationProperties result v0.2.0 hr=0x%08lX seen=%ld suppressed=%ld",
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
                           L"GetRegistrationProperties result v0.2.0 hr=0x%08lX seen=%ld suppressed=%ld",
                           (unsigned long)E_OUTOFMEMORY, seen, suppressed);
                LogLine(buf);
            }
            return E_OUTOFMEMORY;
        }
        memset(p, 0, sizeof(APO_REG_PROPERTIES) + 2 * sizeof(IID));
        p->clsid = CLSID_ApoProbe;
        p->Flags = (APO_FLAG)(APO_FLAG_INPLACE | APO_FLAG_SAMPLESPERFRAME_MUST_MATCH |
                              APO_FLAG_FRAMESPERSECOND_MUST_MATCH | APO_FLAG_BITSPERSAMPLE_MUST_MATCH);
        wcsncpy_s(p->szFriendlyName, kFriendlyName, _TRUNCATE);
        wcsncpy_s(p->szCopyrightInfo, L"tami (prototype)", _TRUNCATE);
        p->u32MajorVersion = 2;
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
                           L"GetRegistrationProperties result v0.2.0 hr=0x%08lX flags=%lu ver=%lu.%lu ifaces=%lu seen=%ld suppressed=%ld",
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
        gain_.store(ReadGain());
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
                           L"Initialize v0.2.0 cbDataSize=%u cbSize=%u mode=%s %s discoveryOnly=%d gain=%.3f",
                           cbDataSize, init->APOInit.cbSize, mode,
                           ModeName(init->AudioProcessingMode),
                           init->InitializeForDiscoveryOnly ? 1 : 0,
                           (double)gain_.load());
            } else {
                swprintf_s(buf,
                           L"Initialize v0.2.0 cbDataSize=%u cbSize=%u (cbSize smaller than APOInitSystemEffects2; mode not read) gain=%.3f",
                           cbDataSize, init->APOInit.cbSize, (double)gain_.load());
            }
        } else if (pbyData && cbDataSize >= sizeof(APOInitBaseStruct)) {
            auto* base = reinterpret_cast<const APOInitBaseStruct*>(pbyData);
            swprintf_s(buf,
                       L"Initialize v0.2.0 cbDataSize=%u cbSize=%u (no mode fields; APOInitSystemEffects v1 or smaller) gain=%.3f",
                       cbDataSize, base->cbSize, (double)gain_.load());
        } else {
            swprintf_s(buf, L"Initialize v0.2.0 cbDataSize=%u pbyData=%s gain=%.3f",
                       cbDataSize, pbyData ? L"present" : L"null",
                       (double)gain_.load());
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
        gain_.store(ReadGain()); // pick up tool changes on each new stream
        framesProcessed_.store(0);
        consumer_.SetOutputRate(in.rate);
        consumer_.ResetCounters();
        // Shared-memory ring (v0.2.0): open or create here, never in
        // APOProcess. Any failure leaves shared_ null and the stream is
        // pure passthrough/gain exactly as v0.1.8 (fail-safe).
        ApoSharedClose(sharedMapping_);
        shared_ = nullptr;
        ApoDiagClose(diagMapping_);
        diag_ = nullptr;
        diagClaimId_ = 0;
        if (ApoDiagCreateOrOpen(diagMapping_))
            diag_ = diagMapping_.view;
        wchar_t sharedText[256];
        if (ApoSharedCreateOrOpen(sharedMapping_)) {
            if (sharedMapping_.created)
                ApoSharedInitialize(sharedMapping_.view);
            shared_ = sharedMapping_.view;
            if (ApoSharedIsReady(shared_)) {
                swprintf_s(sharedText,
                           L"shared=ready (%s) enabled=%u senderPid=%u writePos=%llu",
                           sharedMapping_.created ? L"created" : L"existing",
                           shared_->enabled.load(std::memory_order_acquire),
                           shared_->senderPid.load(std::memory_order_acquire),
                           (unsigned long long)shared_->writePos.load(
                               std::memory_order_acquire));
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
        if (diag_ && ApoDiagIsReady(diag_)) {
            diagClaimId_ = g_diagClaimSeq.fetch_add(1) + 1;
            const uint64_t nowTick = GetTickCount64();
            diag_->lockSeq.fetch_add(1, std::memory_order_relaxed);
            diag_->lastLockTick.store(nowTick, std::memory_order_relaxed);
            diag_->lastProcessTick.store(0, std::memory_order_relaxed);
            diag_->rate.store(in.rate, std::memory_order_relaxed);
            diag_->channels.store(in.channels, std::memory_order_relaxed);
            diag_->mode.store(ApoRateMode(in.rate), std::memory_order_relaxed);
            diag_->locked.store(1, std::memory_order_relaxed);
            diag_->active.store(0, std::memory_order_relaxed);
            diag_->replacedFrames.store(0, std::memory_order_relaxed);
            diag_->underruns.store(0, std::memory_order_relaxed);
            diag_->resyncs.store(0, std::memory_order_relaxed);
            uint32_t reason = kApoDiagWaitingSender;
            if (!ApoRateSupported(in.rate)) reason = kApoDiagUnsupportedRate;
            else if (!shared_) reason = kApoDiagSharedFailed;
            else if (!ApoSharedIsReady(shared_)) reason = kApoDiagSharedNotReady;
            diag_->reason.store(reason, std::memory_order_relaxed);
            if (shared_ && ApoSharedIsReady(shared_)) {
                diag_->senderEnabled.store(
                    shared_->enabled.load(std::memory_order_acquire),
                    std::memory_order_relaxed);
                diag_->senderPid.store(
                    shared_->senderPid.load(std::memory_order_acquire),
                    std::memory_order_relaxed);
                diag_->heartbeatTick.store(
                    shared_->heartbeatTick.load(std::memory_order_acquire),
                    std::memory_order_relaxed);
            }
            // Publish claim last; UpdateDiag self-heals rate/mode/locked
            // every buffer if another instance raced this Lock.
            diag_->claimId.store(diagClaimId_, std::memory_order_release);
        }
        locked_.store(true);
        wchar_t buf[640];
        swprintf_s(buf, L"LockForProcess v0.64.21 kind=%s tag=0x%04X container=%u validBits=%u channels=%u rate=%u mode=%u maxFrames=%u gain=%.3f %s",
                   KindName(in.kind), in.formatTag, in.containerBytes, in.validBits,
                   in.channels, in.rate, ApoRateMode(in.rate),
                   ppInputConnections[0]->u32MaxFrameCount, (double)gain_.load(),
                   sharedText);
        LogLine(buf);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE UnlockForProcess() override {
        locked_.store(false);
        // Replacement transitions were counted in atomics during
        // APOProcess (no I/O there); report them here, then release the
        // mapping so a later sender/APO pair starts from a clean object
        // once every holder has closed it.
        wchar_t buf[512];
        swprintf_s(buf,
                   L"UnlockForProcess framesProcessed=%llu sharedStarts=%llu sharedStops=%llu sharedResyncs=%llu sharedUnderruns=%llu sharedReplacedFrames=%llu lastStopReason=%u",
                   (unsigned long long)framesProcessed_.load(),
                   (unsigned long long)consumer_.starts(),
                   (unsigned long long)consumer_.stops(),
                   (unsigned long long)consumer_.resyncs(),
                   (unsigned long long)consumer_.underruns(),
                   (unsigned long long)consumer_.replacedFrames(),
                   consumer_.lastStopReason());
        LogLine(buf);
        if (diag_ && ApoDiagIsReady(diag_)
            && diag_->claimId.load(std::memory_order_acquire) == diagClaimId_) {
            diag_->lastUnlockTick.store(GetTickCount64(),
                                        std::memory_order_relaxed);
            diag_->locked.store(0, std::memory_order_relaxed);
            diag_->active.store(0, std::memory_order_relaxed);
            diag_->reason.store(kApoDiagUnlocked, std::memory_order_relaxed);
            diag_->replacedFrames.store(consumer_.replacedFrames(),
                                        std::memory_order_relaxed);
            diag_->underruns.store(consumer_.underruns(),
                                   std::memory_order_relaxed);
            diag_->resyncs.store(consumer_.resyncs(),
                                 std::memory_order_relaxed);
        }
        shared_ = nullptr;
        ApoSharedClose(sharedMapping_);
        diag_ = nullptr;
        ApoDiagClose(diagMapping_);
        diagClaimId_ = 0;
        consumer_.ResetState();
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
        // Shared-memory replacement (v0.2.0). BeginBuffer decides per
        // buffer: sender alive + fresh backlog (or a crossfade still
        // running) mixes/replaces; otherwise it returns false and the
        // v0.1.8 passthrough/gain path below runs untouched. A
        // BUFFER_SILENT input still emits replacement audio (the
        // microphone being silent must not silence the sender); the
        // silent input contributes zeros to the crossfade. Gain applies
        // to the mixed result, so gain 0 silences the replacement too.
        // Channel mapping: 1ch = (L+R)/2, 2ch = L/R, 3ch+ = L/R on the
        // first two channels and silence (crossfaded) on the rest.
        const uint64_t nowTick = GetTickCount64();
        const bool replace = frames > 0 && dst && shared_
            && ApoRateSupported(format_.rate)
            && consumer_.BeginBuffer(shared_, nowTick, frames);
        UpdateDiag(nowTick);
        if (replace) {
            const float gain = gain_.load(std::memory_order_relaxed);
            const bool inputValid =
                in->u32BufferFlags == BUFFER_VALID && src != nullptr;
            const UINT32 channels = format_.channels;  // 1..32 (ParseFormat)
            for (UINT32 frame = 0; frame < frames; ++frame) {
                const ApoRingConsumer::Frame ring =
                    consumer_.NextFrame(shared_);
                // Decode the whole input frame before writing any of it
                // (in-place src == dst stays safe).
                float input[32] = {};
                if (ring.fade < 1.0f && inputValid) {
                    for (UINT32 ch = 0; ch < channels; ++ch)
                        input[ch] = DecodeSample(
                            src, format_.kind,
                            (size_t)frame * channels + ch);
                }
                for (UINT32 ch = 0; ch < channels; ++ch) {
                    float ringSample;
                    if (channels == 1)
                        ringSample = (ring.left + ring.right) * 0.5f;
                    else if (ch == 0)
                        ringSample = ring.left;
                    else if (ch == 1)
                        ringSample = ring.right;
                    else
                        ringSample = 0.0f;
                    const float mixed = (1.0f - ring.fade) * input[ch] +
                                        ring.fade * ringSample;
                    EncodeSample(dst, format_.kind,
                                 (size_t)frame * channels + ch,
                                 mixed * gain);
                }
            }
            out->u32BufferFlags = BUFFER_VALID;
            framesProcessed_.fetch_add(frames, std::memory_order_relaxed);
            return;
        }
        if (in->u32BufferFlags != BUFFER_VALID || frames == 0) {
            out->u32BufferFlags = BUFFER_SILENT;
            return;
        }
        if (!src || !dst) { out->u32BufferFlags = BUFFER_SILENT; return; }
        const float gain = gain_.load(std::memory_order_relaxed);
        const size_t samples = (size_t)in->u32ValidFrameCount * format_.channels;
        const size_t bytes = samples * format_.containerBytes;
        if (gain == 1.0f) {
            if (dst != src) memcpy(dst, src, bytes);
        } else if (gain == 0.0f) {
            memset(dst, 0, bytes);
        } else {
            // Each sample is fully read before its own bytes are written, so
            // in-place (src == dst) processing is safe for every kind.
            switch (format_.kind) {
                case SampleKind::Float32: {
                    const float* s = reinterpret_cast<const float*>(src);
                    float* d = reinterpret_cast<float*>(dst);
                    for (size_t i = 0; i < samples; ++i) d[i] = s[i] * gain;
                    break;
                }
                case SampleKind::Pcm16: {
                    for (size_t i = 0; i < samples; ++i) {
                        int16_t v;
                        memcpy(&v, src + i * 2, 2);
                        int16_t r = (int16_t)ApplyGainClipped(v, gain, -32768, 32767);
                        memcpy(dst + i * 2, &r, 2);
                    }
                    break;
                }
                case SampleKind::Pcm24Packed: {
                    for (size_t i = 0; i < samples; ++i) {
                        const BYTE* p = src + i * 3;
                        int32_t v = (int32_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8) |
                                              ((uint32_t)p[2] << 16));
                        if (v & 0x800000) v |= ~0xFFFFFF; // sign-extend 24 -> 32
                        int32_t r = ApplyGainClipped(v, gain, -8388608, 8388607);
                        BYTE* q = dst + i * 3;
                        q[0] = (BYTE)(r & 0xFF);
                        q[1] = (BYTE)((r >> 8) & 0xFF);
                        q[2] = (BYTE)((r >> 16) & 0xFF);
                    }
                    break;
                }
                case SampleKind::Pcm24In32: {
                    for (size_t i = 0; i < samples; ++i) {
                        int32_t v32;
                        memcpy(&v32, src + i * 4, 4);
                        int32_t v = v32 >> 8; // left-justified 24-bit value
                        int32_t r = ApplyGainClipped(v, gain, -8388608, 8388607) << 8;
                        memcpy(dst + i * 4, &r, 4);
                    }
                    break;
                }
                case SampleKind::Pcm32: {
                    for (size_t i = 0; i < samples; ++i) {
                        int32_t v;
                        memcpy(&v, src + i * 4, 4);
                        // int32 range does not fit int32 lo/hi arithmetic in
                        // ApplyGainClipped's return for hi=INT32_MAX fine, but
                        // lo must be INT32_MIN exactly.
                        int32_t r = ApplyGainClipped(v, gain, INT32_MIN, INT32_MAX);
                        memcpy(dst + i * 4, &r, 4);
                    }
                    break;
                }
                default:
                    memset(dst, 0, bytes);
                    break;
            }
        }
        out->u32BufferFlags = BUFFER_VALID;
        framesProcessed_.fetch_add(in->u32ValidFrameCount, std::memory_order_relaxed);
    }
    UINT32 STDMETHODCALLTYPE CalcInputFrames(UINT32 u32OutputFrameCount) override {
        return u32OutputFrameCount;
    }
    UINT32 STDMETHODCALLTYPE CalcOutputFrames(UINT32 u32InputFrameCount) override {
        return u32InputFrameCount;
    }

private:
    // Atomic shared-memory writes only; no allocation/lock/I/O in RT path.
    void UpdateDiag(uint64_t nowTick) {
        if (!diag_ || diagClaimId_ == 0 || !ApoDiagIsReady(diag_)
            || diag_->claimId.load(std::memory_order_relaxed) != diagClaimId_)
            return;
        diag_->rate.store(format_.rate, std::memory_order_relaxed);
        diag_->channels.store(format_.channels, std::memory_order_relaxed);
        diag_->mode.store(ApoRateMode(format_.rate),
                          std::memory_order_relaxed);
        diag_->locked.store(1, std::memory_order_relaxed);
        diag_->lastProcessTick.store(nowTick, std::memory_order_relaxed);
        diag_->active.store(consumer_.active() ? 1 : 0,
                            std::memory_order_relaxed);
        diag_->replacedFrames.store(consumer_.replacedFrames(),
                                    std::memory_order_relaxed);
        diag_->underruns.store(consumer_.underruns(),
                               std::memory_order_relaxed);
        diag_->resyncs.store(consumer_.resyncs(),
                             std::memory_order_relaxed);
        uint32_t reason = kApoDiagWaitingSender;
        if (!ApoRateSupported(format_.rate)) {
            reason = kApoDiagUnsupportedRate;
        } else if (!shared_) {
            reason = kApoDiagSharedFailed;
        } else if (!ApoSharedIsReady(shared_)) {
            reason = kApoDiagSharedNotReady;
        } else {
            diag_->senderEnabled.store(
                shared_->enabled.load(std::memory_order_relaxed),
                std::memory_order_relaxed);
            diag_->senderPid.store(
                shared_->senderPid.load(std::memory_order_relaxed),
                std::memory_order_relaxed);
            diag_->heartbeatTick.store(
                shared_->heartbeatTick.load(std::memory_order_relaxed),
                std::memory_order_relaxed);
            if (consumer_.active()) reason = kApoDiagActive;
            else if (!ApoSharedSenderValid(shared_, nowTick))
                reason = kApoDiagSenderInvalid;
        }
        diag_->reason.store(reason, std::memory_order_relaxed);
    }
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
                           L"%s entry v0.2.0 req=%s/%uch/%uHz/c%u/v%u tag=0x%04X opp=%s ppSupported=%s seen=%ld suppressed=%ld",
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
            // is visible in apo.log instead of looking like "never loaded".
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
                           L"%s result v0.2.0 hr=0x%08lX req=%s/%uch/%uHz opp=%s seen=%ld suppressed=%ld",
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
        explicit NonDelegatingUnknown(ApoProbe* self) : self_(self) {}
        HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void** ppv) override {
            return self_->NonDelegatingQueryInterface(riid, ppv);
        }
        ULONG STDMETHODCALLTYPE AddRef() override { return self_->NonDelegatingAddRef(); }
        ULONG STDMETHODCALLTYPE Release() override { return self_->NonDelegatingRelease(); }
        ApoProbe* self_;
    };
    IUnknown* outer_;  // controlling unknown when aggregated; not owned
    NonDelegatingUnknown nonDelegatingUnknown_{this};
    std::atomic<long> ref_{1};
    std::atomic<float> gain_{1.0f};
    std::atomic<unsigned long long> framesProcessed_{0};
    FormatInfo format_{};
    std::atomic<bool> locked_{false};
    // Shared-memory replacement (v0.2.0). sharedMapping_/shared_ are set
    // in LockForProcess and cleared in UnlockForProcess; APOProcess only
    // reads shared_ and the consumer state (no open/close in RT path).
    ApoSharedMapping sharedMapping_;
    ApoSharedMemory* shared_ = nullptr;
    ApoDiagMapping diagMapping_;
    ApoDiagMemory* diag_ = nullptr;
    unsigned long long diagClaimId_ = 0;
    ApoRingConsumer consumer_;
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
                           L"CreateInstance entry v0.2.0 riid=%s name=%s aggregation=%d ppv=%s seen=%ld suppressed=%ld",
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
            // v0.1.7 log quoted at the top of this file.)
            *ppv = nullptr;
            hr = CLASS_E_NOAGGREGATION;
        } else {
            auto* obj = new (std::nothrow) ApoProbe(pUnkOuter);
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
                           L"CreateInstance result v0.2.0 hr=0x%08lX riid=%s name=%s aggregation=%d seen=%ld suppressed=%ld",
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
    // distinguishable from "graph never adopted the APO" in apo.log.
    // v0.1.7 also records the requested riid and the returned hr: in the
    // v0.1.6 retry loop this was the last visible step, so whether the
    // engine asked for IClassFactory (and got it) or something else is
    // the first thing to establish.
    const bool ourClsid = IsEqualCLSID(rclsid, CLSID_ApoProbe) != FALSE;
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
                       L"DllGetClassObject entry v0.2.0 riid=%s name=%s rclsid=%s ourClsid=%d ppv=%s seen=%ld suppressed=%ld",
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
                       L"DllGetClassObject result v0.2.0 hr=0x%08lX riid=%s name=%s ourClsid=%d seen=%ld suppressed=%ld",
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
// DisableProtectedAudioDG are handled by ApoProbeTool (with backup/restore).
// Keep in sync with WriteRegistration() in ApoProbeTool.cpp.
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
              SetRegDword(HKEY_LOCAL_MACHINE, apoKey, L"MajorVersion", 2) &&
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
