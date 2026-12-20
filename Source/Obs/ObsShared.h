// ObsShared.h (v0.63) - 配信バス→OBS直結の共有メモリ契約。
// ミキサー(Main.cpp の送信側)とOBSプラグイン(ObsPlugin.cpp の
// 受信側)で単一の定義を共有する。APO方式(v0.61)と同じレイアウト・
// 作法で、名前とmagicだけが違う:
//  - 48kHzステレオfloat32、リング48000フレーム(1秒)
//  - writePosは単調な通し番号。送信側がリングへ書いてから
//    releaseストアで公開する
//  - enabled=1 かつ heartbeat が500ms以内の時だけ受信側が音を出す。
//    送信停止・ミキサー終了・クラッシュでは無音に戻る
//    (APOの「実マイクへ戻る」と違い、OBS側は無音がフェイルセーフ)
//  - マッピングはLocal名前空間(同一セッション・同一ユーザー)。
//    OBSとミキサーは同じデスクトップで動く前提なのでGlobal不要で、
//    作成権限の問題も起きない。作るのはミキサー側、OBS側は開くだけ。
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace obsShared
{
    inline constexpr std::uint32_t kMagic = 0x4C504F42u; // 'LPOB'
    inline constexpr std::uint32_t kVersion = 1;
    inline constexpr std::uint32_t kRate = 48000;
    inline constexpr std::uint32_t kChannels = 2;
    inline constexpr std::uint32_t kRingFrames = 48000;
    inline constexpr std::uint64_t kHeartbeatTimeoutMs = 500;
    inline constexpr const wchar_t* kMappingName =
        L"Local\\LatencyProbeObsSharedV1";
    inline constexpr const wchar_t* kMutexName =
        L"Local\\LatencyProbeObsSenderV1";

    struct SharedMemory
    {
        std::atomic<std::uint32_t> magic;
        std::uint32_t version;
        std::uint32_t sampleRate;
        std::uint32_t channels;
        std::atomic<std::uint64_t> writePos;
        std::atomic<std::uint64_t> heartbeatTick;
        std::atomic<std::uint32_t> enabled;
        std::atomic<std::uint32_t> senderPid;
        float ring[kRingFrames * kChannels];
    };
    static_assert (std::atomic<std::uint32_t>::is_always_lock_free,
                   "shared-memory atomics must be lock-free");
    static_assert (std::atomic<std::uint64_t>::is_always_lock_free,
                   "shared-memory atomics must be lock-free");
    // APO契約(ApoShared.h)とレイアウト一致を固定する
    static_assert (offsetof (SharedMemory, writePos) == 16, "layout");
    static_assert (offsetof (SharedMemory, heartbeatTick) == 24, "layout");
    static_assert (offsetof (SharedMemory, enabled) == 32, "layout");
    static_assert (offsetof (SharedMemory, senderPid) == 36, "layout");
    static_assert (offsetof (SharedMemory, ring) == 40, "layout");
}
