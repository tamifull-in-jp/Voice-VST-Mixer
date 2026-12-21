// RenderApoShared.h - shared-memory contract between TvVsmRenderApo.dll
// (inside audiodg, Local Service; GFX slot of an unused render endpoint)
// and TVVSM (normal user session), v0.64.10.
//
// Direction is the reverse of ApoShared.h (microphone replacement):
// the render APO is the writer. While TVVSM (the receiver) is enabled
// with a fresh heartbeat, the APO absorbs the endpoint mix: it silences
// the endpoint output and writes the front L/R, resampled to 48 kHz
// stereo float32, into a 1-second ring. TVVSM reads the ring into a
// channel feed, so the game audio can be EQ'd and heard in the ear bus
// without doubling (the game is routed to an unused endpoint, and that
// endpoint itself is silenced). When the receiver is dead/absent the
// APO is pure passthrough (fail-safe; the endpoint is unused, so even
// passthrough cannot double with the ear bus).
//
// Multiple APO instances: only one instance may write the ring
// (writer claim below). The first instance to process claims the ring
// and refreshes its claim heartbeat every buffer; other instances
// silence their endpoint but do not write (so two endpoints/instances
// can never interleave frames into one ring). If the owner's claim
// heartbeat goes stale (>1 s, e.g. its stream stopped), another
// instance may steal the claim with a CAS on the old claim id; the new
// owner continues from the current writePos so the reader sees one
// continuous stream. The owner releases the claim at UnlockForProcess.
//
// Real-time rules: RenderApoProducer::ProcessFrame / Publish run inside
// APOProcess. They only touch atomics and the ring: no allocation, no
// locks, no I/O, no blocking. Mapping open/create happens outside the
// real-time path (LockForProcess / TVVSM worker thread) only.
#pragma once

#include <atomic>
#include <cmath>
#include <cstddef>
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
// normal user usually does NOT have: TVVSM therefore tries to create,
// and on failure retries opening (the APO, running as Local Service in
// audiodg, creates it when the endpoint stream locks). Whoever creates
// it attaches a DACL granting Authenticated Users / Local Service /
// SYSTEM full access, so the other side can open it either way. This is
// a different name/layout from the microphone APO (ApoShared.h), so the
// two never share a mapping.
static const wchar_t* kRenderApoSharedName = L"Global\\TVVSMRenderApoSharedV1";

static const uint32_t kRenderApoSharedMagic = 0x54565241u;  // 'TVRA'
static const uint32_t kRenderApoSharedVersion = 1;
static const uint32_t kRenderApoSharedSampleRate = 48000;
static const uint32_t kRenderApoSharedChannels = 2;
static const uint32_t kRenderApoSharedRingFrames = 48000;  // 1 s at 48 kHz

static const uint64_t kRenderApoReceiverTimeoutMs = 500;
static const uint64_t kRenderApoClaimTimeoutMs = 1000;
// Reader resync target when it falls more than this behind (worker
// stall): skip to this many frames behind writePos instead of playing
// stale audio.
static const uint64_t kRenderApoReaderResyncBacklog = 960;  // 20 ms

struct RenderApoSharedMemory {
    // Written LAST by the creator (release store); readers acquire-load
    // it before trusting any other field. An existing mapping is never
    // re-initialized, so a second opener cannot wipe a live ring.
    std::atomic<uint32_t> magic;
    uint32_t version;
    uint32_t sampleRate;
    uint32_t channels;
    // Frame serial number of the next frame the APO writer will write.
    // Writer: write ring data, then release-store writePos.
    // Reader: acquire-load writePos, then read ring data below it.
    std::atomic<uint64_t> writePos;
    // GetTickCount64 of the last APOProcess buffer on any instance
    // (updated even in passthrough, so TVVSM can tell "APO reached"
    // apart from "APO never loaded").
    std::atomic<uint64_t> writerHeartbeatTick;
    // Endpoint sample rate of the claiming writer (status display).
    std::atomic<uint32_t> writerRate;
    // Writer claim: nonzero id of the instance allowed to write the
    // ring; claimTick is refreshed by the owner every buffer.
    std::atomic<uint32_t> writerClaimId;
    std::atomic<uint64_t> writerClaimTick;
    // Receiver (TVVSM) side: absorption happens only while enabled==1
    // and receiverHeartbeatTick is fresh.
    std::atomic<uint64_t> receiverHeartbeatTick;
    std::atomic<uint32_t> receiverEnabled;
    std::atomic<uint32_t> receiverPid;  // owner of the receiver side
    float ring[kRenderApoSharedRingFrames * kRenderApoSharedChannels];
};

static_assert(std::atomic<uint32_t>::is_always_lock_free,
              "shared-memory atomics must be lock-free");
static_assert(std::atomic<uint64_t>::is_always_lock_free,
              "shared-memory atomics must be lock-free");
static_assert(offsetof(RenderApoSharedMemory, writePos) == 16, "layout");
static_assert(offsetof(RenderApoSharedMemory, writerHeartbeatTick) == 24,
              "layout");
static_assert(offsetof(RenderApoSharedMemory, writerRate) == 32, "layout");
static_assert(offsetof(RenderApoSharedMemory, writerClaimId) == 36, "layout");
static_assert(offsetof(RenderApoSharedMemory, writerClaimTick) == 40, "layout");
static_assert(offsetof(RenderApoSharedMemory, receiverHeartbeatTick) == 48,
              "layout");
static_assert(offsetof(RenderApoSharedMemory, receiverEnabled) == 56, "layout");
static_assert(offsetof(RenderApoSharedMemory, receiverPid) == 60, "layout");
static_assert(offsetof(RenderApoSharedMemory, ring) == 64, "layout");

// Creator only, on a freshly created (zero-filled) mapping. All fields
// are written before the magic release-store that publishes them.
inline void RenderApoSharedInitialize(RenderApoSharedMemory* shared) {
    shared->version = kRenderApoSharedVersion;
    shared->sampleRate = kRenderApoSharedSampleRate;
    shared->channels = kRenderApoSharedChannels;
    shared->writePos.store(0, std::memory_order_relaxed);
    shared->writerHeartbeatTick.store(0, std::memory_order_relaxed);
    shared->writerRate.store(0, std::memory_order_relaxed);
    shared->writerClaimId.store(0, std::memory_order_relaxed);
    shared->writerClaimTick.store(0, std::memory_order_relaxed);
    shared->receiverHeartbeatTick.store(0, std::memory_order_relaxed);
    shared->receiverEnabled.store(0, std::memory_order_relaxed);
    shared->receiverPid.store(0, std::memory_order_relaxed);
    std::memset(shared->ring, 0, sizeof(shared->ring));
    shared->magic.store(kRenderApoSharedMagic, std::memory_order_release);
}

// True once the creator has finished initializing and the layout matches
// what this build expects. Safe to call from the real-time path.
inline bool RenderApoSharedIsReady(const RenderApoSharedMemory* shared) {
    if (!shared) return false;
    if (shared->magic.load(std::memory_order_acquire) != kRenderApoSharedMagic)
        return false;
    return shared->version == kRenderApoSharedVersion &&
           shared->sampleRate == kRenderApoSharedSampleRate &&
           shared->channels == kRenderApoSharedChannels;
}

// The receiver counts as alive only while enabled and its heartbeat is
// fresh. This is the fail-safe: a crashed/killed TVVSM stops
// heartbeating and the APO returns to passthrough within the timeout,
// so the endpoint is never left silenced with nobody listening.
inline bool RenderApoReceiverValid(const RenderApoSharedMemory* shared,
                                   uint64_t nowTick) {
    if (!RenderApoSharedIsReady(shared)) return false;
    if (shared->receiverEnabled.load(std::memory_order_acquire) != 1)
        return false;
    uint64_t heartbeat =
        shared->receiverHeartbeatTick.load(std::memory_order_acquire);
    if (heartbeat == 0 || heartbeat > nowTick) return false;
    return nowTick - heartbeat <= kRenderApoReceiverTimeoutMs;
}

// --- Receiver side (TVVSM) ---------------------------------------------------
// Claim/refresh the receiver side. Returns false when another receiver
// process is alive (fresh heartbeat, different pid): the caller must
// not enable or read, so two TVVSM instances never fight over one ring.
// A stale receiver is taken over. Benign races between two starters are
// resolved by pid: whoever stored last owns it, and the other sees a
// foreign fresh pid on its next cycle and backs off.
inline bool RenderApoReceiverTouch(RenderApoSharedMemory* shared,
                                   uint32_t pid, uint64_t nowTick) {
    if (!RenderApoSharedIsReady(shared) || pid == 0) return false;
    const uint32_t owner = shared->receiverPid.load(std::memory_order_acquire);
    if (owner != 0 && owner != pid &&
        shared->receiverEnabled.load(std::memory_order_acquire) == 1) {
        const uint64_t heartbeat =
            shared->receiverHeartbeatTick.load(std::memory_order_acquire);
        if (heartbeat != 0 && heartbeat <= nowTick &&
            nowTick - heartbeat <= kRenderApoReceiverTimeoutMs)
            return false;  // another live receiver owns the ring
    }
    shared->receiverPid.store(pid, std::memory_order_relaxed);
    shared->receiverHeartbeatTick.store(nowTick, std::memory_order_relaxed);
    shared->receiverEnabled.store(1, std::memory_order_release);
    return true;
}

// Stop receiving. Only the owning pid may clear enabled, so closing one
// TVVSM instance cannot silence absorption for another.
inline void RenderApoReceiverStop(RenderApoSharedMemory* shared, uint32_t pid) {
    if (!shared || pid == 0) return;
    if (shared->receiverPid.load(std::memory_order_acquire) == pid) {
        shared->receiverEnabled.store(0, std::memory_order_release);
        shared->receiverHeartbeatTick.store(0, std::memory_order_relaxed);
        // receiverPid is left as-is: with enabled==0 the next toucher
        // takes over immediately, and the pid remains as a diagnostic.
    }
}

#ifdef _WIN32
struct RenderApoSharedMapping {
    HANDLE handle = nullptr;
    RenderApoSharedMemory* view = nullptr;
    bool created = false;  // true: we created it and must initialize it
    DWORD error = ERROR_SUCCESS;
};

inline void RenderApoSharedClose(RenderApoSharedMapping& mapping) {
    if (mapping.view) UnmapViewOfFile(mapping.view);
    if (mapping.handle) CloseHandle(mapping.handle);
    mapping = RenderApoSharedMapping{};
}

// Open an existing mapping only (never creates).
inline bool RenderApoSharedOpenExisting(RenderApoSharedMapping& mapping) {
    mapping = RenderApoSharedMapping{};
    HANDLE handle =
        OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, kRenderApoSharedName);
    if (!handle) {
        mapping.error = GetLastError();
        return false;
    }
    void* view = MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0,
                               sizeof(RenderApoSharedMemory));
    if (!view) {
        mapping.error = GetLastError();
        CloseHandle(handle);
        return false;
    }
    mapping.handle = handle;
    mapping.view = static_cast<RenderApoSharedMemory*>(view);
    mapping.created = false;
    return true;
}

// Create the mapping (with the cross-account DACL) or open the existing
// one. ERROR_ALREADY_EXISTS decides initialization: only the creator
// initializes; an opener of an existing mapping must not touch the
// header. The caller initializes via RenderApoSharedInitialize when
// created==true, and otherwise waits for RenderApoSharedIsReady.
inline bool RenderApoSharedCreateOrOpen(RenderApoSharedMapping& mapping) {
    mapping = RenderApoSharedMapping{};
    // D:(A;;GA;;;AU)(A;;GA;;;LS)(A;;GA;;;SY)
    //   AU = Authenticated Users (TVVSM, normal session)
    //   LS = Local Service       (audiodg)
    //   SY = SYSTEM
    // GA = GENERIC_ALL. Note: this deliberately lets any local user
    // write the ring / toggle absorption (prototype trade-off, same as
    // the microphone APO); absorption only happens while a receiver
    // heartbeats, and the endpoint is expected to be unused.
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
        (DWORD)sizeof(RenderApoSharedMemory), kRenderApoSharedName);
    DWORD error = GetLastError();  // ERROR_ALREADY_EXISTS if it was there
    LocalFree(descriptor);
    if (!handle) {
        mapping.error = error;
        return false;
    }
    void* view = MapViewOfFile(handle, FILE_MAP_ALL_ACCESS, 0, 0,
                               sizeof(RenderApoSharedMemory));
    if (!view) {
        mapping.error = GetLastError();
        CloseHandle(handle);
        return false;
    }
    mapping.handle = handle;
    mapping.view = static_cast<RenderApoSharedMemory*>(view);
    mapping.created = error != ERROR_ALREADY_EXISTS;
    return true;
}
#endif  // _WIN32

// --- Writer side (render APO instance) ---------------------------------------
// One producer per APO instance. BeginBuffer decides absorption and
// claim ownership for one APOProcess buffer; ProcessFrame resamples
// front L/R to 48 kHz into the ring (owner only); Publish release-stores
// writePos. Non-owner instances still absorb (silence) but write
// nothing. Counters are atomics read at UnlockForProcess.
class RenderApoProducer {
public:
    // claimId must be nonzero and unique per instance (pid ^ counter).
    explicit RenderApoProducer(uint32_t claimId) : claimId_(claimId) {}

    void ResetState() {
        owner_ = false;
        absorbing_ = false;
        writePos_ = 0;
        prevLeft_ = 0.0f;
        prevRight_ = 0.0f;
        phase_ = 0.0;
        havePrev_ = false;
        unpublished_ = 0;
    }
    void ResetCounters() {
        absorbedBuffers_.store(0, std::memory_order_relaxed);
        passthroughBuffers_.store(0, std::memory_order_relaxed);
        ownerBuffers_.store(0, std::memory_order_relaxed);
        nonOwnerBuffers_.store(0, std::memory_order_relaxed);
        writtenFrames_.store(0, std::memory_order_relaxed);
        claimSteals_.store(0, std::memory_order_relaxed);
    }
    uint64_t absorbedBuffers() const {
        return absorbedBuffers_.load(std::memory_order_relaxed);
    }
    uint64_t passthroughBuffers() const {
        return passthroughBuffers_.load(std::memory_order_relaxed);
    }
    uint64_t ownerBuffers() const {
        return ownerBuffers_.load(std::memory_order_relaxed);
    }
    uint64_t nonOwnerBuffers() const {
        return nonOwnerBuffers_.load(std::memory_order_relaxed);
    }
    uint64_t writtenFrames() const {
        return writtenFrames_.load(std::memory_order_relaxed);
    }
    uint64_t claimSteals() const {
        return claimSteals_.load(std::memory_order_relaxed);
    }
    bool absorbing() const { return absorbing_; }
    bool owner() const { return owner_; }

    // Decide this buffer. Returns true when the endpoint output must be
    // silenced (receiver alive), false for passthrough. Also refreshes
    // the writer heartbeat (any instance) and the claim heartbeat
    // (owner), and tries to claim/steal when absorbing without owning.
    bool BeginBuffer(RenderApoSharedMemory* shared, uint64_t nowTick,
                     uint32_t endpointRate) {
        absorbing_ = false;
        if (!RenderApoSharedIsReady(shared)) {
            owner_ = false;
            return false;
        }
        shared->writerHeartbeatTick.store(nowTick, std::memory_order_relaxed);
        if (!RenderApoReceiverValid(shared, nowTick)) {
            // Fail-safe passthrough. Keep the claim (if ours) so a
            // receiver restart resumes without a steal fight, but do
            // not refresh the claim heartbeat: if this stream then
            // stops, the claim goes stale and can be stolen.
            passthroughBuffers_.fetch_add(1, std::memory_order_relaxed);
            return false;
        }
        absorbing_ = true;
        absorbedBuffers_.fetch_add(1, std::memory_order_relaxed);
        if (TryClaim(shared, nowTick)) {
            ownerBuffers_.fetch_add(1, std::memory_order_relaxed);
            shared->writerClaimTick.store(nowTick, std::memory_order_relaxed);
            shared->writerRate.store(endpointRate, std::memory_order_relaxed);
        } else {
            nonOwnerBuffers_.fetch_add(1, std::memory_order_relaxed);
        }
        return true;
    }

    // Feed one endpoint frame (front L/R). Writes resampled 48 kHz
    // frames into the ring when absorbing and owning; otherwise only
    // tracks the previous frame so a later absorption start does not
    // jump from a stale sample. NaN/Inf are sanitized to 0.
    void ProcessFrame(RenderApoSharedMemory* shared, float left, float right,
                      uint32_t endpointRate) {
        if (!std::isfinite(left)) left = 0.0f;
        if (!std::isfinite(right)) right = 0.0f;
        if (!absorbing_ || !owner_ || !shared) {
            prevLeft_ = left;
            prevRight_ = right;
            havePrev_ = true;
            phase_ = 0.0;
            return;
        }
        if (endpointRate == kRenderApoSharedSampleRate || endpointRate == 0) {
            WriteFrame(shared, left, right);  // exact copy, no lag
            prevLeft_ = left;
            prevRight_ = right;
            havePrev_ = true;
            phase_ = 0.0;
            return;
        }
        // Linear resample to 48 kHz. phase_ is the position of the next
        // output frame inside the [prev, current] segment, in input
        // frames; step is input frames per output frame. This lags the
        // endpoint by one input frame, which is inaudible here and
        // keeps the math branch-light for the real-time path.
        if (!havePrev_) {
            prevLeft_ = left;
            prevRight_ = right;
            havePrev_ = true;
            phase_ = 0.0;
            return;
        }
        const double step =
            (double)endpointRate / (double)kRenderApoSharedSampleRate;
        while (phase_ < 1.0) {
            const float w1 = (float)phase_;
            const float w0 = 1.0f - w1;
            WriteFrame(shared, prevLeft_ * w0 + left * w1,
                       prevRight_ * w0 + right * w1);
            phase_ += step;
        }
        phase_ -= 1.0;
        prevLeft_ = left;
        prevRight_ = right;
    }

    // Publish written frames. Called at least once per buffer; also
    // called mid-buffer by WriteFrame every 64 frames so the reader's
    // backlog sawtooth stays small on long engine periods.
    void Publish(RenderApoSharedMemory* shared) {
        if (!shared || !owner_ || unpublished_ == 0) return;
        shared->writePos.store(writePos_, std::memory_order_release);
        writtenFrames_.fetch_add(unpublished_, std::memory_order_relaxed);
        unpublished_ = 0;
    }

    // Release the claim at UnlockForProcess (non-real-time). Only our
    // own claim is cleared.
    void ReleaseClaim(RenderApoSharedMemory* shared) {
        if (!shared) return;
        uint32_t expected = claimId_;
        shared->writerClaimId.compare_exchange_strong(
            expected, 0, std::memory_order_acq_rel);
        owner_ = false;
        absorbing_ = false;
    }

private:
    bool TryClaim(RenderApoSharedMemory* shared, uint64_t nowTick) {
        uint32_t current =
            shared->writerClaimId.load(std::memory_order_acquire);
        if (current == claimId_) {
            if (!owner_) {
                // Regained/kept ownership after a pause: continue from
                // the published position, never rewind the reader.
                writePos_ = shared->writePos.load(std::memory_order_acquire);
                unpublished_ = 0;
            }
            owner_ = true;
            return true;
        }
        const uint64_t claimTick =
            shared->writerClaimTick.load(std::memory_order_acquire);
        const bool stale = current == 0 || claimTick == 0 ||
                           claimTick > nowTick ||
                           nowTick - claimTick > kRenderApoClaimTimeoutMs;
        if (!stale) {
            owner_ = false;
            return false;
        }
        // Claim a free slot or steal a stale one. CAS on the observed
        // value: exactly one stealer wins; losers silence only.
        if (shared->writerClaimId.compare_exchange_strong(
                current, claimId_, std::memory_order_acq_rel)) {
            if (current != 0)
                claimSteals_.fetch_add(1, std::memory_order_relaxed);
            writePos_ = shared->writePos.load(std::memory_order_acquire);
            unpublished_ = 0;
            phase_ = 0.0;
            owner_ = true;
            return true;
        }
        owner_ = false;
        return false;
    }

    void WriteFrame(RenderApoSharedMemory* shared, float left, float right) {
        const uint32_t slot =
            (uint32_t)(writePos_ % kRenderApoSharedRingFrames) *
            kRenderApoSharedChannels;
        shared->ring[slot] = left;
        shared->ring[slot + 1] = right;
        ++writePos_;
        ++unpublished_;
        if (unpublished_ >= 64) Publish(shared);
    }

    const uint32_t claimId_;
    bool owner_ = false;
    bool absorbing_ = false;
    uint64_t writePos_ = 0;
    uint32_t unpublished_ = 0;
    float prevLeft_ = 0.0f;
    float prevRight_ = 0.0f;
    double phase_ = 0.0;
    bool havePrev_ = false;
    std::atomic<uint64_t> absorbedBuffers_{0};
    std::atomic<uint64_t> passthroughBuffers_{0};
    std::atomic<uint64_t> ownerBuffers_{0};
    std::atomic<uint64_t> nonOwnerBuffers_{0};
    std::atomic<uint64_t> writtenFrames_{0};
    std::atomic<uint64_t> claimSteals_{0};
};

// --- Reader side (TVVSM worker) ----------------------------------------------
// One reader per TVVSM process. Poll copies fresh interleaved frames
// into the caller's buffer. The first poll after Reset skips everything
// already in the ring (only fresh audio is played). If the reader falls
// more than a ring behind (worker stall / writer burst), it resyncs to
// kRenderApoReaderResyncBacklog behind writePos instead of replaying
// stale audio or reading overwritten frames.
class RenderApoReader {
public:
    void Reset() {
        started_ = false;
        readPos_ = 0;
        resyncs_ = 0;
    }
    uint64_t resyncs() const { return resyncs_; }
    // Frames currently waiting in the ring (for latency display).
    uint64_t Backlog(const RenderApoSharedMemory* shared) const {
        if (!started_ || !RenderApoSharedIsReady(shared)) return 0;
        const uint64_t writePos =
            shared->writePos.load(std::memory_order_acquire);
        return writePos > readPos_ ? writePos - readPos_ : 0;
    }

    // Copy up to maxFrames interleaved stereo frames; returns the count.
    uint32_t Poll(const RenderApoSharedMemory* shared, float* outInterleaved,
                  uint32_t maxFrames) {
        if (!RenderApoSharedIsReady(shared) || !outInterleaved ||
            maxFrames == 0)
            return 0;
        const uint64_t writePos =
            shared->writePos.load(std::memory_order_acquire);
        if (!started_) {
            readPos_ = writePos;  // fresh audio only
            started_ = true;
            return 0;
        }
        if (writePos < readPos_) {  // writer restarted from a new mapping
            readPos_ = writePos;
            ++resyncs_;
            return 0;
        }
        uint64_t avail = writePos - readPos_;
        if (avail > kRenderApoSharedRingFrames - 4800) {
            // Overrun (or near it): the oldest frames may already be
            // overwritten. Jump near the head; the feed's own priming
            // covers the resulting short gap with silence/fade.
            readPos_ = writePos > kRenderApoReaderResyncBacklog
                           ? writePos - kRenderApoReaderResyncBacklog
                           : writePos;
            avail = writePos - readPos_;
            ++resyncs_;
        }
        const uint32_t count =
            (uint32_t)(avail < maxFrames ? avail : maxFrames);
        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t slot =
                (uint32_t)((readPos_ + i) % kRenderApoSharedRingFrames) *
                kRenderApoSharedChannels;
            float left = shared->ring[slot];
            float right = shared->ring[slot + 1];
            if (!std::isfinite(left)) left = 0.0f;
            if (!std::isfinite(right)) right = 0.0f;
            outInterleaved[i * 2] = left;
            outInterleaved[i * 2 + 1] = right;
        }
        readPos_ += count;
        return count;
    }

private:
    bool started_ = false;
    uint64_t readPos_ = 0;
    uint64_t resyncs_ = 0;
};
