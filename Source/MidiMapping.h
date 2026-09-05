#pragma once
#include <array>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace voxchord::mapping
{
inline constexpr int targetCount = 5;
inline constexpr const char* ids[] = { "inputGainDb", "outputLevel", "character", "spread", "dryWet" };
inline constexpr const char* names[] = { "Input Gain", "Output", "Character Amount", "Spread", "Dry/Wet" };
enum class Mode { pickup, relative };
struct Binding { int channel = 0, cc = 0; Mode mode = Mode::pickup; };
inline bool valid (Binding b) { return b.channel >= 1 && b.channel <= 16 && b.cc >= 0 && b.cc < 120; }

// AudioDeviceManager serialises callbacks from all inputs. Route edits and
// callback-owned state changes require synchronous removal of all receivers.
inline constexpr int deviceCount = 16;
class Core
{
public:
    void configure (const std::array<Binding, targetCount>& bindings, int device = 0)
    {
        auto& d = devices[device];
        d.bindings = bindings;
        for (auto& s : d.states) { s.previous = -1; s.caught = false; s.activeEpoch.store (0); }
        cancelLearn();
    }
    // Called with all receivers detached: discard only this editor's queued
    // motion. Other devices keep their fractional motion and Pickup history.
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
    void clear()
    {
        cancelLearn();
        for (auto& t : targets) { t.pending.store (0); t.seen = 0; }
        for (auto& d : devices)
            for (auto& s : d.states) { s.previous = -1; s.caught = false; s.activeEpoch.store (0); }
    }
    void external (int i, float value)
    {
        auto& t = targets[i];
        const auto old = t.reference.load();
        uint32_t bits = 0; std::memcpy (&bits, &value, sizeof (bits));
        // Parameter listeners are serialised by APVTS for each parameter.
        t.reference.store (((old >> 32) + 1) << 32 | bits);
    }
    void receive (int channel, int cc, int value, int device = 0) noexcept
    {
        if (! valid ({ channel, cc }) || value < 0 || value > 127) return;
        if (learning.load() == device)
        {
            int empty = 0;
            candidate.compare_exchange_strong (empty, (channel << 8) | (cc + 1));
            return;
        }
        // Five routes per device: bounded and smaller than 16 full CC tables.
        auto& d = devices[device];
        int i = 0;
        for (; i < targetCount; ++i)
            if (d.bindings[i].channel == channel && d.bindings[i].cc == cc) break;
        if (i == targetCount) return;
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
            if (value == 0 || value == 64) return;
            const int delta = value < 64 ? value : value - 128;
            next = std::clamp (t.current + float (delta) / 127.0f, 0.0f, 1.0f);
        }
        else
        {
            const float physical = float (value) / 127.0f;
            if (! state.caught)
                state.caught = std::abs (physical - t.current) <= 0.5f / 127.0f
                    || (state.previous >= 0 && (state.previous - t.current) * (physical - t.current) <= 0);
            state.previous = physical;
            if (! state.caught) return;
            next = physical;
        }
        if (next != t.current) resetOthers (i, device);
        t.current = next; t.owner = device;
        uint32_t bits = 0; std::memcpy (&bits, &next, sizeof (bits));
        state.activeEpoch.store (epoch);
        t.pending.store ((uint64_t (epoch) << 32) | bits);
    }
    bool take (int i, float& value)
    {
        const auto command = targets[i].pending.exchange (0);
        if (command == 0 || (command >> 32) != (targets[i].reference.load() >> 32)) return false;
        const auto bits = static_cast<uint32_t> (command);
        std::memcpy (&value, &bits, sizeof (value));
        return true;
    }
    bool acquired (int i, int device = 0) const
    { return devices[device].states[i].activeEpoch.load() == static_cast<uint32_t> (targets[i].reference.load() >> 32); }
    void beginLearn (int device = 0) { candidate.store (0); learning.store (device); }
    void cancelLearn() { learning.store (-1); candidate.store (0); }
    int getCandidate() const { return candidate.load(); }
private:
    struct State { std::atomic<uint32_t> activeEpoch { 0 }; bool caught = false; float previous = -1; };
    struct Device { std::array<Binding, targetCount> bindings {}; std::array<State, targetCount> states; };
    struct Target
    {
        std::atomic<uint64_t> reference { uint64_t (1) << 32 }, pending { 0 };
        uint32_t seen = 0;
        float current = 0;
        int owner = -1;
    };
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
    std::atomic<int> learning { -1 }, candidate { 0 };
};
}
