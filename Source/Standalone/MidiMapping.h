#pragma once
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

// Standalone の MIDI Mapping: コントローラーの CC でパラメータを動かす
namespace voxchord::mapping
{
// CC を割り当てられるパラメータ。ids はパラメータ ID、names は画面の表示名
inline constexpr int targetCount = 5;
inline constexpr const char* ids[] = { "inputGainDb", "outputLevel", "character", "spread", "dryWet" };
inline constexpr const char* names[] = { "Input Gain", "Output", "Character Amount", "Spread", "Dry/Wet" };
// pickup は画面の Absolute。ノブが今の値に追いつくまで反映しない。relative はエンコーダーの増減
enum class Mode { pickup, relative };
// 1 つのパラメータへの割り当て。channel が 0 なら割り当てなし
struct Binding { int channel = 0, cc = 0; Mode mode = Mode::pickup; };
// チャンネル 1〜16 の CC 0〜119。120 以上はチャンネルモードのメッセージなので使わない
inline bool valid (Binding b) { return b.channel >= 1 && b.channel <= 16 && b.cc >= 0 && b.cc < 120; }

// 割り当てを持てるデバイスの数
inline constexpr int deviceCount = 16;

// 受け取った CC をパラメータの値に変える
// MIDI Mapping 以外でパラメータが変わるたびに世代 (epoch) を進め、それより前の CC の値は反映しない
// AudioDeviceManager はすべての入力のコールバックを直列に呼ぶ
// receive 以外から割り当てや受信側の状態を変えるときは、先に受信をすべて止める
class Core
{
public:
    // デバイスの割り当てを設定し、そのデバイスの pickup の状態を消す
    void configure (const std::array<Binding, targetCount>& bindings, int device = 0)
    {
        auto& d = devices[device];
        d.bindings = bindings;
        for (auto& s : d.states) { s.previous = -1; s.caught = false; s.activeEpoch.store (0); }
        cancelLearn();
    }
    // このデバイスが動かしてまだ反映されていない値を捨て、そのパラメータは今の値から pickup し直す
    // ほかのデバイスが動かしているパラメータには触れない。受信をすべて止めてから呼ぶ
    void discardPending (int device, const std::array<float, targetCount>& actual)
    {
        for (int i = 0; i < targetCount; ++i)
        {
            auto& t = targets[i];
            if (t.owner == device && t.pending.exchange (0) != 0)
            {
                t.current = actual[i];
                resetOthers (i, -1);
            }
        }
    }
    // 反映待ちの値と、全デバイスの pickup の状態を消す
    void clear()
    {
        cancelLearn();
        for (auto& t : targets) { t.pending.store (0); t.seen = 0; }
        for (auto& d : devices)
            for (auto& s : d.states) { s.previous = -1; s.caught = false; s.activeEpoch.store (0); }
    }
    // MIDI Mapping 以外でパラメータが変わったときに呼ぶ。世代を 1 つ進め、新しい値を記録する
    void external (int i, float value)
    {
        auto& t = targets[i];
        const auto old = t.reference.load();
        uint32_t bits = 0; std::memcpy (&bits, &value, sizeof (bits));
        // APVTS は 1 つのパラメータのリスナーを同時には呼ばないので、読んでから書いてよい
        t.reference.store (((old >> 32) + 1) << 32 | bits);
    }
    // MIDI 入力のコールバックから呼ぶ。CC 1 つを処理し、新しい値を pending に置く
    void receive (int channel, int cc, int value, int device = 0) noexcept
    {
        if (! valid ({ channel, cc }) || value < 0 || value > 127) return;

        // Learn 中は最初に来た CC だけを候補として記録する
        if (learning.load() == device)
        {
            int empty = 0;
            candidate.compare_exchange_strong (empty, (channel << 8) | (cc + 1));
            return;
        }

        // 割り当てを探す。デバイスごとに 5 つしかないので CC の表は作らず順に比べる
        auto& d = devices[device];
        int i = 0;
        for (; i < targetCount; ++i)
            if (d.bindings[i].channel == channel && d.bindings[i].cc == cc) break;
        if (i == targetCount) return;

        // ほかからパラメータが変わっていたら、その値を起点にして全デバイスに pickup し直させる
        auto& t = targets[i];
        const auto ref = t.reference.load();
        const auto epoch = static_cast<uint32_t> (ref >> 32);
        if (epoch != t.seen)
        {
            t.seen = epoch;
            const auto bits = static_cast<uint32_t> (ref);
            std::memcpy (&t.current, &bits, sizeof (t.current));
            resetOthers (i, -1);
        }

        auto& state = d.states[i];
        float next = t.current;
        if (d.bindings[i].mode == Mode::relative)
        {
            // 2 の補数の増減: 1〜63 は増やし、65〜127 は減らす。1 あたり全範囲の 1/127
            if (value == 0 || value == 64) return;
            const int delta = value < 64 ? value : value - 128;
            next = std::clamp (t.current + float (delta) / 127.0f, 0.0f, 1.0f);
        }
        else
        {
            // pickup: ノブが今の値に半目盛り以内まで近づくか、今の値をまたいだら追従を始める
            const float physical = float (value) / 127.0f;
            if (! state.caught)
                state.caught = std::abs (physical - t.current) <= 0.5f / 127.0f
                    || (state.previous >= 0 && (state.previous - t.current) * (physical - t.current) <= 0);
            state.previous = physical;
            if (! state.caught) return;
            next = physical;
        }

        // 値が変わればほかのデバイスは pickup し直す。pending には世代と値を一緒に置く
        if (next != t.current) resetOthers (i, device);
        t.current = next; t.owner = device;
        uint32_t bits = 0; std::memcpy (&bits, &next, sizeof (bits));
        state.activeEpoch.store (epoch);
        t.pending.store ((uint64_t (epoch) << 32) | bits);
    }
    // pending の値を取り出す。置いた後にほかからパラメータが変わっていれば捨てる
    bool take (int i, float& value)
    {
        const auto command = targets[i].pending.exchange (0);
        if (command == 0 || (command >> 32) != (targets[i].reference.load() >> 32)) return false;
        const auto bits = static_cast<uint32_t> (command);
        std::memcpy (&value, &bits, sizeof (value));
        return true;
    }
    // このデバイスがパラメータをつかんでいるか。ほかから値が変わるか、ほかのデバイスが動かすと外れる
    bool acquired (int i, int device = 0) const
    { return devices[device].states[i].activeEpoch.load() == static_cast<uint32_t> (targets[i].reference.load() >> 32); }

    // Learn: 指定したデバイスから最初に来た CC を候補にする
    void beginLearn (int device = 0) { candidate.store (0); learning.store (device); }
    void cancelLearn() { learning.store (-1); candidate.store (0); }
    int getCandidate() const { return candidate.load(); }
private:
    // デバイスとパラメータの組ごとの pickup の状態。previous は前回のノブの位置で、-1 はまだ来ていない
    struct State { std::atomic<uint32_t> activeEpoch { 0 }; bool caught = false; float previous = -1; };
    struct Device { std::array<Binding, targetCount> bindings {}; std::array<State, targetCount> states; };

    // パラメータごとの状態
    // reference は外から設定された最新の値、pending は反映待ちの値で 0 なら値なし
    // どちらも上位 32 ビットが世代、下位 32 ビットが float の値
    // seen は受信側が最後に読んだ世代、current は受信側から見た今の値、owner は最後に動かしたデバイス
    struct Target
    {
        std::atomic<uint64_t> reference { uint64_t (1) << 32 }, pending { 0 };
        uint32_t seen = 0;
        float current = 0;
        int owner = -1;
    };
    // source 以外のデバイスに、このパラメータを pickup し直させる。source が -1 なら全デバイス
    void resetOthers (int target, int source) noexcept
    {
        for (int d = 0; d < deviceCount; ++d)
            if (d != source)
            {
                auto& s = devices[d].states[target];
                s.caught = false; s.previous = -1; s.activeEpoch.store (0);
            }
    }
    static_assert (std::atomic<uint64_t>::is_always_lock_free);
    std::array<Target, targetCount> targets;
    std::array<Device, deviceCount> devices;
    // learning は Learn 中のデバイス (なければ -1)。candidate は (channel << 8) | (cc + 1) で、0 は候補なし
    std::atomic<int> learning { -1 }, candidate { 0 };
};
}
