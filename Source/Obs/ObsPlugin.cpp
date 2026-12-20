// ObsPlugin.cpp (v0.63) - OBS直結プラグイン(配信バス受信ソース)。
//
// ミキサーが共有メモリ Local\LatencyProbeObsSharedV1 へ書く配信バス
// (48kHzステレオfloat32)を読み、OBSの音声ソースとして出す。
// 仮想ケーブル不要で「同じ声を配信にも」届けるための受け口。
// 契約は ObsShared.h が単一定義(APO方式と同じレイアウト・作法)。
//
// フェイルセーフ:
//  - ミキサー未起動・マッピング無し・enabled=0・heartbeat途絶
//    (500ms)では何も出さない(無音)。古い音を繰り返さない。
//  - 滞留が目標(960フレーム=20ms)から大きく外れたら読み位置を
//    合わせ直す。読み速度は経過時間ペーシングで、滞留の偏りに
//    応じて±0.5%だけ微調整してクロックずれを吸収する。
//  - 一時的にデータが足りない分は無音で埋めてタイムラインを保つ
//    (音声ブロック途絶300msまでは送信側が無音を書くので通常は
//    起きない。ワーカー瞬断時の保険)。
//
// OBS API: 公式ヘッダ(obs-studio 30.2.3)をCMake FetchContentで取得。
// リンクは obs.dll 向けに生成したインポートライブラリ(obs.def)。
// 使う関数は obs_register_source_s(登録マクロの実体) /
// obs_source_output_audio の2つだけ。
// タイムスタンプはQPC由来(os_gettime_nsと同じ時計)。
#include <obs-module.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <thread>
#include <vector>

#if defined(_WIN32)
 #define WIN32_LEAN_AND_MEAN
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#endif

#include "ObsShared.h"

OBS_DECLARE_MODULE()
OBS_MODULE_AUTHOR("tami")

MODULE_EXPORT const char* obs_module_name(void)
{
    return "TVVSM OBS";
}
MODULE_EXPORT const char* obs_module_description(void)
{
    return "TVVSM (Tami Voice VST Stream Mixer) stream bus input (shared memory).";
}

namespace
{
using obsShared::SharedMemory;

constexpr std::uint64_t kTargetBacklog = 960;   // 20ms
constexpr std::uint64_t kPrimeBacklog = 1440;   // 30ms溜まったら開始
constexpr std::uint64_t kMaxBacklog = 4800;     // 100ms超は合わせ直す
constexpr int kMaxChunkFrames = 4800;           // 1回の出力上限100ms

std::uint64_t qpcNowNs()
{
#if defined(_WIN32)
    static const double freq = []
    {
        LARGE_INTEGER f {};
        QueryPerformanceFrequency (&f);
        return f.QuadPart > 0 ? (double) f.QuadPart : 1.0;
    }();
    LARGE_INTEGER c {};
    QueryPerformanceCounter (&c);
    return (std::uint64_t) ((double) c.QuadPart / freq * 1.0e9);
#else
    return (std::uint64_t) std::chrono::duration_cast<std::chrono::nanoseconds> (
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}
std::uint64_t tickNowMs()
{
#if defined(_WIN32)
    return (std::uint64_t) GetTickCount64();
#else
    return (std::uint64_t) std::chrono::duration_cast<std::chrono::milliseconds> (
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

struct StreamBusSource
{
    obs_source_t* source = nullptr;
    std::thread worker;
    std::atomic<bool> quit { false };

    // ワーカースレッド専用
#if defined(_WIN32)
    HANDLE mapHandle = nullptr;
#endif
    SharedMemory* shared = nullptr;
    bool primed = false;
    bool episodeSeen = false; // 今の送信エピソード開始位置を記録済みか
    std::uint64_t episodeStartWrite = 0;
    std::uint64_t readPos = 0;
    std::uint64_t nextTimestampNs = 0;
    double dueAccum = 0.0;
    std::uint64_t lastStepNs = 0;
    double backlogEma = 0.0;
    std::vector<float> left, right;

    ~StreamBusSource()
    {
        quit.store (true);
        if (worker.joinable()) worker.join();
        closeMapping();
    }

    void closeMapping()
    {
#if defined(_WIN32)
        if (shared != nullptr) UnmapViewOfFile (shared);
        if (mapHandle != nullptr) CloseHandle (mapHandle);
        mapHandle = nullptr;
#endif
        shared = nullptr;
        primed = false;
    }

    bool openMapping()
    {
#if defined(_WIN32)
        // 作るのはミキサー側。ここでは開くだけ(無ければ待つ)。
        mapHandle = OpenFileMappingW (FILE_MAP_READ, FALSE,
                                      obsShared::kMappingName);
        if (mapHandle == nullptr) return false;
        void* view = MapViewOfFile (mapHandle, FILE_MAP_READ, 0, 0,
                                    sizeof (SharedMemory));
        if (view == nullptr)
        {
            CloseHandle (mapHandle);
            mapHandle = nullptr;
            return false;
        }
        shared = static_cast<SharedMemory*> (view);
        return true;
#else
        return false;
#endif
    }

    bool sharedReady() const
    {
        return shared != nullptr
            && shared->magic.load (std::memory_order_acquire)
                   == obsShared::kMagic
            && shared->version == obsShared::kVersion
            && shared->sampleRate == obsShared::kRate
            && shared->channels == obsShared::kChannels;
    }

    bool senderLive (std::uint64_t nowMs) const
    {
        if (! sharedReady()) return false;
        if (shared->enabled.load (std::memory_order_acquire) != 1)
            return false;
        const std::uint64_t hb =
            shared->heartbeatTick.load (std::memory_order_acquire);
        return hb != 0 && hb <= nowMs
            && nowMs - hb <= obsShared::kHeartbeatTimeoutMs;
    }

    void outputChunk (int frames, int realFrames)
    {
        if (frames <= 0) return;
        if ((int) left.size() < frames)
        {
            left.assign ((size_t) frames, 0.0f);
            right.assign ((size_t) frames, 0.0f);
        }
        for (int i = 0; i < realFrames; ++i)
        {
            const std::uint32_t slot = (std::uint32_t) (
                (readPos + (std::uint64_t) i) % obsShared::kRingFrames)
                * obsShared::kChannels;
            float l = shared->ring[slot];
            float r = shared->ring[slot + 1];
            if (! std::isfinite (l)) l = 0.0f;
            if (! std::isfinite (r)) r = 0.0f;
            left[(size_t) i] = l;
            right[(size_t) i] = r;
        }
        for (int i = realFrames; i < frames; ++i)
            left[(size_t) i] = right[(size_t) i] = 0.0f;
        readPos += (std::uint64_t) realFrames;

        obs_source_audio audio {};
        audio.data[0] = reinterpret_cast<const std::uint8_t*> (left.data());
        audio.data[1] = reinterpret_cast<const std::uint8_t*> (right.data());
        audio.frames = (std::uint32_t) frames;
        audio.speakers = SPEAKERS_STEREO;
        audio.format = AUDIO_FORMAT_FLOAT_PLANAR;
        audio.samples_per_sec = obsShared::kRate;
        audio.timestamp = nextTimestampNs;
        obs_source_output_audio (source, &audio);
        nextTimestampNs += (std::uint64_t) frames * 1000000000ull
                           / obsShared::kRate;
    }

    void step()
    {
        const std::uint64_t nowMs = tickNowMs();
        const std::uint64_t nowNs = qpcNowNs();
        if (shared == nullptr && ! openMapping())
        {
            primed = false;
            return;
        }
        if (! senderLive (nowMs))
        {
            // 形式不一致のマッピングは掴み続けない(作り直しを待つ)。
            // enabled/heartbeatだけの停止は同じマッピングで再開する。
            if (shared != nullptr
                && shared->magic.load (std::memory_order_acquire)
                       == obsShared::kMagic
                && ! sharedReady())
                closeMapping();
            primed = false;
            episodeSeen = false;
            dueAccum = 0.0;
            lastStepNs = nowNs;
            return;
        }
        const std::uint64_t writePos =
            shared->writePos.load (std::memory_order_acquire);
        if (! primed)
        {
            // 今のエピソードで書かれた新鮮な音が溜まるまで待つ。
            // 絶対値判定だとOFF→ON再開時にリング末尾の旧音声を
            // 再生してしまうため、開始位置からの差で見る。
            if (! episodeSeen)
            {
                episodeSeen = true;
                episodeStartWrite = writePos;
                return;
            }
            if (writePos < episodeStartWrite
                || writePos - episodeStartWrite < kPrimeBacklog)
                return;
            readPos = writePos - kTargetBacklog;
            primed = true;
            dueAccum = 0.0;
            lastStepNs = nowNs;
            backlogEma = (double) kTargetBacklog;
            nextTimestampNs = nowNs
                - kTargetBacklog * 1000000000ull / obsShared::kRate;
            return;
        }
        std::uint64_t backlog = writePos >= readPos ? writePos - readPos : 0;
        if (backlog > kMaxBacklog || writePos < readPos)
        {
            // ワーカー瞬断・送信再開等でずれたら合わせ直す。
            // タイムスタンプも今基準へ戻し、OBS側の再同期に任せる。
            readPos = writePos >= kTargetBacklog
                          ? writePos - kTargetBacklog : 0;
            backlog = writePos - readPos;
            backlogEma = (double) backlog;
            nextTimestampNs = nowNs
                - backlog * 1000000000ull / obsShared::kRate;
            dueAccum = 0.0;
            lastStepNs = nowNs;
            return;
        }
        double dt = (double) (nowNs - lastStepNs) / 1.0e9;
        lastStepNs = nowNs;
        if (dt < 0.0) dt = 0.0;
        if (dt > 0.1) dt = 0.1; // 長い停止分の繰り越し禁止
        const double alpha = dt / (dt + 0.25);
        backlogEma += ((double) backlog - backlogEma) * alpha;
        double adj = (backlogEma - (double) kTargetBacklog) * 5.2e-6;
        if (adj > 0.005) adj = 0.005;
        if (adj < -0.005) adj = -0.005;
        dueAccum += dt * (double) obsShared::kRate * (1.0 + adj);
        if (dueAccum > (double) kMaxChunkFrames)
            dueAccum = (double) kMaxChunkFrames;
        const int frames = (int) dueAccum;
        if (frames <= 0) return;
        dueAccum -= (double) frames;
        const int real = (int) (backlog < (std::uint64_t) frames
                                    ? backlog : (std::uint64_t) frames);
        outputChunk (frames, real);
    }

    void workerLoop()
    {
        while (! quit.load (std::memory_order_relaxed))
        {
            step();
#if defined(_WIN32)
            Sleep (5);
#else
            std::this_thread::sleep_for (std::chrono::milliseconds (5));
#endif
        }
    }
};

const char* sourceGetName (void*)
{
    // OBSのソース追加一覧に出る名前(UTF-8)
    return "TVVSM 配信バス";
}
void* sourceCreate (obs_data_t*, obs_source_t* source)
{
    auto* data = new StreamBusSource();
    data->source = source;
    try { data->worker = std::thread ([data] { data->workerLoop(); }); }
    catch (...) { /* スレッドが作れなければ無音ソースになる */ }
    return data;
}
void sourceDestroy (void* data)
{
    delete static_cast<StreamBusSource*> (data);
}

obs_source_info streamBusInfo {};
} // namespace

MODULE_EXPORT bool obs_module_load(void)
{
    streamBusInfo.id = "latencyprobe_stream_bus";
    streamBusInfo.type = OBS_SOURCE_TYPE_INPUT;
    streamBusInfo.output_flags = OBS_SOURCE_AUDIO | OBS_SOURCE_DO_NOT_DUPLICATE;
    streamBusInfo.get_name = sourceGetName;
    streamBusInfo.create = sourceCreate;
    streamBusInfo.destroy = sourceDestroy;
    obs_register_source (&streamBusInfo);
    return true;
}
