// ApoShared.h - shared-memory contract between ApoProbe.dll (inside
// audiodg, Local Service) and ApoSender.exe (normal user session), v0.2.0.
//
// The sender writes stereo float32 audio at 48 kHz into a 1-second ring;
// each APO instance reads it with its own fractional read position and
// replaces the microphone input while the sender is alive. This header is
// the single definition of the layout, the open/create helpers (with the
// DACL that lets Local Service and a normal user share one mapping), and
// the consumer state machine, so the DLL, the sender, the tool status
// display, and the offline logic tests all use exactly the same code.
//
// Real-time rules: ApoRingConsumer::BeginBuffer / NextFrame run inside
// APOProcess. They only load atomics and read the ring: no allocation, no
// locks, no I/O, no blocking. Mapping open/create happens outside the
// real-time path (LockForProcess / sender startup) only.
#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sddl.h>  // ConvertStringSecurityDescriptorToSecurityDescriptorW
#endif

// Global\ so the mapping is visible across sessions/services. Creating an
// object in the Global namespace needs SeCreateGlobalPrivilege, which a
// normal user usually does NOT have: the sender therefore tries to create,
// and on failure retries opening (the APO, running as Local Service in
// audiodg, creates it when a microphone stream locks). Whoever creates it
// attaches a DACL granting Authenticated Users / Local Service / SYSTEM
// full access, so the other side can open it either way.
static const wchar_t* kApoSharedName = L"Global\\LatencyProbeApoProbeSharedV1";

static const uint32_t kApoSharedMagic = 0x4C504153u;  // 'LPAS'
static const uint32_t kApoSharedVersion = 1;
static const uint32_t kApoSharedSampleRate = 48000;
static const uint32_t kApoSharedChannels = 2;
// v0.64.21: the ring stays 48 kHz, but the APO output (Discord/game VC
// endpoint) may be 44.1/48/96 kHz. The consumer converts 48 kHz ring
// audio to the locked output rate; other rates stay passthrough.
inline bool ApoRateSupported(uint32_t rate) {
    return rate == 44100 || rate == 48000 || rate == 96000;
}
inline uint32_t ApoRateMode(uint32_t rate) {
    return rate == 44100 ? 1 : rate == 48000 ? 2 : rate == 96000 ? 3 : 0;
}
static const uint32_t kApoSharedRingFrames = 48000;  // 1 second at 48 kHz

// Consumer tuning (see ApoRingConsumer below).
static const double kApoTargetBacklogFrames = 960.0;   // 20 ms at 48 kHz
static const double kApoResyncBacklogFrames = 4800.0;  // 100 ms: re-sync
static const uint32_t kApoFadeFrames = 128;            // crossfade length
static const uint64_t kApoHeartbeatTimeoutMs = 500;
static const double kApoMaxRatioAdjust = 0.005;        // read speed 1 +/- 0.5%

struct ApoSharedMemory {
    // Written LAST by the creator (release store); readers acquire-load it
    // before trusting any other field. An existing mapping is never
    // re-initialized, so a second opener cannot wipe a live ring.
    std::atomic<uint32_t> magic;
    uint32_t version;
    uint32_t sampleRate;
    uint32_t channels;
    // Frame serial number of the next frame the sender will write.
    // Sender: write ring data, then release-store writePos.
    // Consumer: acquire-load writePos, then read ring data below it.
    std::atomic<uint64_t> writePos;
    // GetTickCount64 of the sender's last write (updated every chunk).
    std::atomic<uint64_t> heartbeatTick;
    std::atomic<uint32_t> enabled;    // 1 while a sender is streaming
    std::atomic<uint32_t> senderPid;  // for status display / double-start
    float ring[kApoSharedRingFrames * kApoSharedChannels];  // interleaved L/R
};

static_assert(std::atomic<uint32_t>::is_always_lock_free,
              "shared-memory atomics must be lock-free");
static_assert(std::atomic<uint64_t>::is_always_lock_free,
              "shared-memory atomics must be lock-free");

// Creator only, on a freshly created (zero-filled) mapping. All fields are
// written before the magic release-store that publishes them.
inline void ApoSharedInitialize(ApoSharedMemory* shared) {
    shared->version = kApoSharedVersion;
    shared->sampleRate = kApoSharedSampleRate;
    shared->channels = kApoSharedChannels;
    shared->writePos.store(0, std::memory_order_relaxed);
    shared->heartbeatTick.store(0, std::memory_order_relaxed);
    shared->enabled.store(0, std::memory_order_relaxed);
    shared->senderPid.store(0, std::memory_order_relaxed);
    std::memset(shared->ring, 0, sizeof(shared->ring));
    shared->magic.store(kApoSharedMagic, std::memory_order_release);
}

// True once the creator has finished initializing and the layout matches
// what this build expects. Safe to call from the real-time path.
inline bool ApoSharedIsReady(const ApoSharedMemory* shared) {
    if (!shared) return false;
    if (shared->magic.load(std::memory_order_acquire) != kApoSharedMagic)
        return false;
    return shared->version == kApoSharedVersion &&
           shared->sampleRate == kApoSharedSampleRate &&
           shared->channels == kApoSharedChannels;
}

// A sender counts as alive only while enabled and its heartbeat is fresh.
// This is the fail-safe: a crashed/killed sender stops heartbeating and
// every APO instance falls back to passthrough within the timeout.
inline bool ApoSharedSenderValid(const ApoSharedMemory* shared,
                                 uint64_t nowTick) {
    if (!ApoSharedIsReady(shared)) return false;
    if (shared->enabled.load(std::memory_order_acquire) != 1) return false;
    uint64_t heartbeat = shared->heartbeatTick.load(std::memory_order_acquire);
    if (heartbeat == 0 || heartbeat > nowTick) return false;
    return nowTick - heartbeat <= kApoHeartbeatTimeoutMs;
}


// --- APO diagnostics back-channel (v0.64.21) ------------------------------
// Separate mapping so the proven V1 audio ring layout is untouched. The
// most recently locked APO instance claims it; TVVSM only opens existing.
static const wchar_t* kApoDiagName = L"Global\\LatencyProbeApoProbeDiagV1";
static const uint32_t kApoDiagMagic = 0x4C504144u;  // 'LPAD'
static const uint32_t kApoDiagVersion = 1;
enum ApoDiagReason : uint32_t {
    kApoDiagNone = 0,
    kApoDiagUnsupportedRate = 1,
    kApoDiagSharedFailed = 2,
    kApoDiagSharedNotReady = 3,
    kApoDiagSenderInvalid = 4,
    kApoDiagActive = 5,
    kApoDiagUnlocked = 6,
    kApoDiagWaitingSender = 7,
};
struct ApoDiagMemory {
    std::atomic<uint32_t> magic;
    uint32_t version;
    std::atomic<uint64_t> claimId;
    std::atomic<uint64_t> lockSeq;
    std::atomic<uint64_t> lastLockTick;
    std::atomic<uint64_t> lastUnlockTick;
    std::atomic<uint64_t> lastProcessTick;
    std::atomic<uint32_t> rate;
    std::atomic<uint32_t> channels;
    std::atomic<uint32_t> mode;      // 0 unsupported, 1=44.1k, 2=48k, 3=96k
    std::atomic<uint32_t> reason;    // ApoDiagReason
    std::atomic<uint32_t> locked;
    std::atomic<uint32_t> active;
    std::atomic<uint32_t> senderEnabled;
    std::atomic<uint32_t> senderPid;
    std::atomic<uint64_t> heartbeatTick;
    std::atomic<uint64_t> replacedFrames;
    std::atomic<uint64_t> underruns;
    std::atomic<uint64_t> resyncs;
};
inline void ApoDiagInitialize(ApoDiagMemory* d) {
    d->version = kApoDiagVersion;
    d->claimId.store(0, std::memory_order_relaxed);
    d->lockSeq.store(0, std::memory_order_relaxed);
    d->lastLockTick.store(0, std::memory_order_relaxed);
    d->lastUnlockTick.store(0, std::memory_order_relaxed);
    d->lastProcessTick.store(0, std::memory_order_relaxed);
    d->rate.store(0, std::memory_order_relaxed);
    d->channels.store(0, std::memory_order_relaxed);
    d->mode.store(0, std::memory_order_relaxed);
    d->reason.store(kApoDiagNone, std::memory_order_relaxed);
    d->locked.store(0, std::memory_order_relaxed);
    d->active.store(0, std::memory_order_relaxed);
    d->senderEnabled.store(0, std::memory_order_relaxed);
    d->senderPid.store(0, std::memory_order_relaxed);
    d->heartbeatTick.store(0, std::memory_order_relaxed);
    d->replacedFrames.store(0, std::memory_order_relaxed);
    d->underruns.store(0, std::memory_order_relaxed);
    d->resyncs.store(0, std::memory_order_relaxed);
    d->magic.store(kApoDiagMagic, std::memory_order_release);
}
inline bool ApoDiagIsReady(const ApoDiagMemory* d) {
    return d && d->magic.load(std::memory_order_acquire) == kApoDiagMagic
        && d->version == kApoDiagVersion;
}

#ifdef _WIN32
struct ApoDiagMapping {
    HANDLE handle = nullptr;
    ApoDiagMemory* view = nullptr;
    bool created = false;
    DWORD error = ERROR_SUCCESS;
};
inline void ApoDiagClose(ApoDiagMapping& m) {
    if (m.view) UnmapViewOfFile(m.view);
    if (m.handle) CloseHandle(m.handle);
    m = ApoDiagMapping{};
}
inline bool ApoDiagCreateOrOpen(ApoDiagMapping& m) {
    m = ApoDiagMapping{};
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:(A;;GA;;;AU)(A;;GA;;;LS)(A;;GA;;;SY)", SDDL_REVISION_1,
            &descriptor, nullptr)) {
        m.error = GetLastError();
        return false;
    }
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;
    SetLastError(ERROR_SUCCESS);
    HANDLE handle = CreateFileMappingW(
        INVALID_HANDLE_VALUE, &attributes, PAGE_READWRITE, 0,
        (DWORD)sizeof(ApoDiagMemory), kApoDiagName);
    DWORD error = GetLastError();
    LocalFree(descriptor);
    if (!handle) { m.error = error; return false; }
    void* view = MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0,
                               sizeof(ApoDiagMemory));
    if (!view) {
        m.error = GetLastError();
        CloseHandle(handle);
        return false;
    }
    m.handle = handle;
    m.view = static_cast<ApoDiagMemory*>(view);
    m.created = error != ERROR_ALREADY_EXISTS;
    if (m.created) ApoDiagInitialize(m.view);
    return true;
}
inline bool ApoDiagOpenExisting(ApoDiagMapping& m) {
    m = ApoDiagMapping{};
    HANDLE handle = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, kApoDiagName);
    if (!handle) { m.error = GetLastError(); return false; }
    void* view = MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0,
                               sizeof(ApoDiagMemory));
    if (!view) {
        m.error = GetLastError();
        CloseHandle(handle);
        return false;
    }
    m.handle = handle;
    m.view = static_cast<ApoDiagMemory*>(view);
    return true;
}
#endif

#ifdef _WIN32
struct ApoSharedMapping {
    HANDLE handle = nullptr;
    ApoSharedMemory* view = nullptr;
    bool created = false;  // true: we created it and must initialize it
    DWORD error = ERROR_SUCCESS;
};

inline void ApoSharedClose(ApoSharedMapping& mapping) {
    if (mapping.view) UnmapViewOfFile(mapping.view);
    if (mapping.handle) CloseHandle(mapping.handle);
    mapping = ApoSharedMapping{};
}

// Open an existing mapping only (never creates). Used by the tool status
// display, so merely looking at the state cannot create the object and
// mask "the APO stream has not started yet".
inline bool ApoSharedOpenExisting(ApoSharedMapping& mapping) {
    mapping = ApoSharedMapping{};
    HANDLE handle = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, kApoSharedName);
    if (!handle) {
        mapping.error = GetLastError();
        return false;
    }
    void* view = MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0,
                               sizeof(ApoSharedMemory));
    if (!view) {
        mapping.error = GetLastError();
        CloseHandle(handle);
        return false;
    }
    mapping.handle = handle;
    mapping.view = static_cast<ApoSharedMemory*>(view);
    mapping.created = false;
    return true;
}

// Create the mapping (with the cross-account DACL) or open the existing
// one. ERROR_ALREADY_EXISTS decides initialization: only the creator
// initializes; an opener of an existing mapping must not touch the header
// (the creator may still be initializing it, or a sender may be live).
// The caller initializes via ApoSharedInitialize when created==true, and
// otherwise waits for ApoSharedIsReady.
inline bool ApoSharedCreateOrOpen(ApoSharedMapping& mapping) {
    mapping = ApoSharedMapping{};
    // D:(A;;GA;;;AU)(A;;GA;;;LS)(A;;GA;;;SY)
    //   AU = Authenticated Users (the sender / mixer, normal session)
    //   LS = Local Service       (audiodg)
    //   SY = SYSTEM
    // GA = GENERIC_ALL. Note: this deliberately lets any local user write
    // the ring (prototype trade-off, documented in README/RESEARCH); the
    // APO only consumes it while enabled + heartbeat-fresh.
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(
            L"D:(A;;GA;;;AU)(A;;GA;;;LS)(A;;GA;;;SY)", SDDL_REVISION_1,
            &descriptor, nullptr)) {
        mapping.error = GetLastError();
        return false;
    }
    SECURITY_ATTRIBUTES attributes{};
    attributes.nLength = sizeof(attributes);
    attributes.lpSecurityDescriptor = descriptor;
    attributes.bInheritHandle = FALSE;
    SetLastError(ERROR_SUCCESS);
    HANDLE handle = CreateFileMappingW(
        INVALID_HANDLE_VALUE, &attributes, PAGE_READWRITE, 0,
        (DWORD)sizeof(ApoSharedMemory), kApoSharedName);
    DWORD error = GetLastError();  // ERROR_ALREADY_EXISTS if it was there
    LocalFree(descriptor);
    if (!handle) {
        mapping.error = error;
        return false;
    }
    void* view = MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0,
                               sizeof(ApoSharedMemory));
    if (!view) {
        mapping.error = GetLastError();
        CloseHandle(handle);
        return false;
    }
    mapping.handle = handle;
    mapping.view = static_cast<ApoSharedMemory*>(view);
    mapping.created = error != ERROR_ALREADY_EXISTS;
    return true;
}
#endif  // _WIN32

// --- Per-instance consumer ---------------------------------------------------
// One ApoRingConsumer per APO instance (Discord / OBS / Windows test can
// each hold their own; there is no shared read position). The consumer
// decides, per buffer, whether the output is pure passthrough or contains
// replacement/crossfade frames, and produces one ring frame at a time.
//
// State machine:
//   passthrough (fade=0, inactive)
//     -> sender valid AND at least target-backlog frames of fresh audio
//        written since the episode gate: resync readPos to
//        writePos-target, fade in over kApoFadeFrames.
//   active (fade -> 1)
//     -> sender invalid (enabled=0 / heartbeat stale): fade out.
//     -> backlog < fade+2 (underrun): fade out using the remaining ring
//        frames; restart only after target frames of new audio arrive.
//     -> backlog > resync threshold (consumer was paused / producer
//        burst): resync readPos to writePos-target, stay active.
//   fading out (fade -> 0): if the sender is valid again and the backlog
//     is sane, fade back in without a read-position jump.
//
// Clock drift: the fractional read position advances by ratio per output
// frame, ratio = (48000/outputRate) * (1 + clamp((backlog-target)/target
// * 0.005, +/-0.005)), smoothed per buffer. Windowed-sinc conversion.
// Counters are atomics recorded in the real-time path and reported by
// UnlockForProcess (no file I/O in APOProcess).
class ApoRingConsumer {
public:
    struct Frame {
        float left;
        float right;
        float fade;  // 0 = pure input, 1 = pure ring
    };
    enum StopReason : uint32_t {
        kStopNone = 0,
        kStopSenderInvalid = 1,
        kStopUnderrun = 2,
    };

    // Processing state only (counters survive; see ResetCounters).
    // Call from LockForProcess / Reset, never concurrently with NextFrame.
    void SetOutputRate(uint32_t rate) {
        outputRate_ = ApoRateSupported(rate) ? rate : 48000;
        baseRatio_ = (double)kApoSharedSampleRate / (double)outputRate_;
        // Same fade duration at every output rate (~2.67 ms).
        fadeFrames_ = (double)kApoFadeFrames * (double)outputRate_
                    / (double)kApoSharedSampleRate;
        // Polyphase coefficients are built here (LockForProcess, non-RT):
        // 1024 phases x 32 taps. APOProcess only does table lookup + MAC,
        // no per-frame trigonometry in audiodg's real-time thread.
        const double cutoff = baseRatio_ > 1.0 ? 0.92 / baseRatio_ : 0.95;
        for (int phase = 0; phase < 1024; ++phase) {
            const double frac = (double)phase / 1024.0;
            double sum = 0.0;
            double raw[32];
            for (int k = -15; k <= 16; ++k) {
                const double d = frac - (double)k;
                const double x = cutoff * d;
                double sinc = 1.0;
                if (std::abs(x) > 1.0e-9) {
                    const double px = 3.14159265358979323846 * x;
                    sinc = std::sin(px) / px;
                }
                const double u = d / 16.0;
                double window = 0.0;
                if (u > -1.0 && u < 1.0) {
                    const double pu = 3.14159265358979323846 * u;
                    window = 0.42 + 0.5 * std::cos(pu)
                           + 0.08 * std::cos(2.0 * pu);
                }
                raw[k + 15] = cutoff * sinc * window;
                sum += raw[k + 15];
            }
            for (int k = 0; k < 32; ++k)
                coeff_[phase][k] = (float)(raw[k] / sum);
        }
        ResetState();
    }
    uint32_t outputRate() const { return outputRate_; }
    void ResetState() {
        active_ = false;
        fade_ = 0.0f;
        readPos_ = 0.0;
        ratio_ = baseRatio_;
        senderWasValid_ = false;
        startGateWritePos_ = 0;
    }
    void ResetCounters() {
        starts_.store(0, std::memory_order_relaxed);
        stops_.store(0, std::memory_order_relaxed);
        resyncs_.store(0, std::memory_order_relaxed);
        underruns_.store(0, std::memory_order_relaxed);
        replacedFrames_.store(0, std::memory_order_relaxed);
        replacedLocal_ = 0;
        lastStopReason_.store(kStopNone, std::memory_order_relaxed);
    }
    uint64_t starts() const { return starts_.load(std::memory_order_relaxed); }
    uint64_t stops() const { return stops_.load(std::memory_order_relaxed); }
    uint64_t resyncs() const { return resyncs_.load(std::memory_order_relaxed); }
    uint64_t underruns() const { return underruns_.load(std::memory_order_relaxed); }
    uint64_t replacedFrames() const {
        return replacedFrames_.load(std::memory_order_relaxed) + replacedLocal_;
    }
    uint32_t lastStopReason() const {
        return lastStopReason_.load(std::memory_order_relaxed);
    }
    bool active() const { return active_; }
    float fade() const { return fade_; }
    double readPos() const { return readPos_; }
    double ratio() const { return ratio_; }

    // Decide the mode for one APOProcess buffer. Returns true when the
    // buffer contains replacement or crossfade frames (the caller must
    // mix per frame); false means pure passthrough (existing fast path).
    bool BeginBuffer(const ApoSharedMemory* shared, uint64_t nowTick,
                     uint32_t frames) {
        if (!shared || frames == 0) return active_ || fade_ > 0.0f;
        const bool valid = ApoSharedSenderValid(shared, nowTick);
        const uint64_t writePos =
            shared->writePos.load(std::memory_order_acquire);
        if (!valid) {
            if (active_) Stop(kStopSenderInvalid);
            senderWasValid_ = false;
            return fade_ > 0.0f;
        }
        if (!senderWasValid_) {
            // New sender episode: require target frames of fresh audio
            // before replacing, so a just-started sender's stale ring
            // tail (previous session) is never played.
            senderWasValid_ = true;
            if (fade_ == 0.0f && !active_)
                startGateWritePos_ = writePos + (uint64_t)kApoTargetBacklogFrames;
        }
        const double backlog = (double)writePos - readPos_;
        if (active_) {
            if (backlog > kApoResyncBacklogFrames || backlog < 0.0) {
                // Consumer paused (or producer burst / writePos reset):
                // jump to the target latency instead of draining slowly.
                readPos_ = (double)writePos - kApoTargetBacklogFrames;
                ratio_ = baseRatio_;
                resyncs_.fetch_add(1, std::memory_order_relaxed);
            } else if (backlog < 176.0) {
                Stop(kStopUnderrun);
                underruns_.fetch_add(1, std::memory_order_relaxed);
                // Restart only once target frames of new audio exist.
                startGateWritePos_ =
                    writePos + (uint64_t)kApoTargetBacklogFrames;
            } else {
                UpdateRatio(backlog, frames);
            }
        } else if (fade_ > 0.0f) {
            // Fading out, sender valid again: resume in place when the
            // backlog is sane (no read-position jump, no click).
            if (backlog >= 176.0 &&
                backlog <= kApoResyncBacklogFrames) {
                active_ = true;
                starts_.fetch_add(1, std::memory_order_relaxed);
                UpdateRatio(backlog, frames);
            } else if (backlog < 176.0) {
                // Nearly dry while fading out: after the fade, require
                // target frames of fresh audio before restarting, so the
                // restart resync cannot replay the ring tail.
                startGateWritePos_ =
                    writePos + (uint64_t)kApoTargetBacklogFrames;
            }
        } else if (writePos >= startGateWritePos_) {
            readPos_ = (double)writePos - kApoTargetBacklogFrames;
            ratio_ = baseRatio_;
            active_ = true;
            starts_.fetch_add(1, std::memory_order_relaxed);
        }
        return active_ || fade_ > 0.0f;
    }

    // Produce one ring frame and advance. Call only when BeginBuffer
    // returned true for this buffer. fade moves by 1/kApoFadeFrames
    // toward 1 while active, toward 0 otherwise.
    Frame NextFrame(const ApoSharedMemory* shared) {
        Frame frame{0.0f, 0.0f, fade_};
        if (!shared) {
            fade_ = 0.0f;
            active_ = false;
            frame.fade = 0.0f;
            return frame;
        }
        const float step = (float)(1.0 / fadeFrames_);
        if (active_) {
            fade_ += step;
            if (fade_ > 1.0f) fade_ = 1.0f;
        } else {
            fade_ -= step;
            if (fade_ < 0.0f) fade_ = 0.0f;
        }
        frame.fade = fade_;
        if (fade_ <= 0.0f) return frame;
        const uint64_t writePos =
            shared->writePos.load(std::memory_order_acquire);
        const double backlog = (double)writePos - readPos_;
        if (active_ && backlog < 176.0) {
            // Producer stalled (or this buffer is longer than the
            // backlog): start fading out while ring frames remain for
            // the crossfade, instead of reading past writePos into
            // stale ring data. Counted once; active_ flips here.
            Stop(kStopUnderrun);
            underruns_.fetch_add(1, std::memory_order_relaxed);
            startGateWritePos_ = writePos + (uint64_t)kApoTargetBacklogFrames;
        }
        if (backlog > 20.0) {
            // 32-tap Blackman windowed-sinc conversion from the 48 kHz
            // ring to 44.1/48/96 kHz. The 960-frame (20 ms) target
            // backlog covers the +16-frame future taps, so every tap is
            // below writePos. Downsampling lowers the cutoff for
            // anti-aliasing; coefficients are normalized per frame.
            const int64_t index = (int64_t)readPos_;
            const double frac = readPos_ - (double)index;
            const int phase = (int)(frac * 1024.0) & 1023;
            double sumL = 0.0, sumR = 0.0;
            for (int k = -15; k <= 16; ++k) {
                const double w = (double)coeff_[phase][k + 15];
                const uint64_t tap = (uint64_t)(index + k);
                const uint32_t slot =
                    (uint32_t)(tap % kApoSharedRingFrames)
                    * kApoSharedChannels;
                sumL += (double)shared->ring[slot] * w;
                sumR += (double)shared->ring[slot + 1] * w;
            }
            frame.left = (float)sumL;
            frame.right = (float)sumR;
            if (!std::isfinite(frame.left)) frame.left = 0.0f;
            if (!std::isfinite(frame.right)) frame.right = 0.0f;
        }
        // backlog <= 1: ring frame stays zero; the fade-out above (or
        // BeginBuffer's underrun check) is already bringing fade to 0.
        readPos_ += ratio_;
        ++replacedLocal_;
        return frame;
    }

private:
    void Stop(StopReason reason) {
        active_ = false;
        stops_.fetch_add(1, std::memory_order_relaxed);
        lastStopReason_.store((uint32_t)reason, std::memory_order_relaxed);
    }
    void UpdateRatio(double backlog, uint32_t frames) {
        double adjust = (backlog - kApoTargetBacklogFrames) /
                        kApoTargetBacklogFrames * kApoMaxRatioAdjust;
        if (adjust > kApoMaxRatioAdjust) adjust = kApoMaxRatioAdjust;
        if (adjust < -kApoMaxRatioAdjust) adjust = -kApoMaxRatioAdjust;
        const double target = baseRatio_ * (1.0 + adjust);
        // Smooth over roughly 10 ms of output audio so the sender's
        // write quantization does not wobble the pitch buffer to buffer.
        const double frames48 = (double)frames * baseRatio_;
        const double alpha = frames48 / (frames48 + 480.0);
        ratio_ += (target - ratio_) * alpha;
    }

    bool active_ = false;
    float fade_ = 0.0f;
    double readPos_ = 0.0;
    uint32_t outputRate_ = 48000;
    double baseRatio_ = 1.0;
    double fadeFrames_ = (double)kApoFadeFrames;
    double ratio_ = 1.0;
    float coeff_[1024][32] {};
    uint64_t replacedLocal_ = 0;
    bool senderWasValid_ = false;
    uint64_t startGateWritePos_ = 0;
    std::atomic<uint64_t> starts_{0};
    std::atomic<uint64_t> stops_{0};
    std::atomic<uint64_t> resyncs_{0};
    std::atomic<uint64_t> underruns_{0};
    std::atomic<uint64_t> replacedFrames_{0};
    std::atomic<uint32_t> lastStopReason_{kStopNone};
};
