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

// One producer: the selected input's JUCE callback. GUI changes routes only
// after removing that callback, which waits for in-flight dispatch to finish.
class Core
{
public:
    Core() { routes.fill (-1); }
    void configure (const std::array<Binding, targetCount>& bindings)
    {
        routes.fill (-1);
        for (int i = 0; i < targetCount; ++i)
        {
            modes[i] = bindings[i].mode;
            if (valid (bindings[i])) routes[(bindings[i].channel - 1) * 120 + bindings[i].cc] = i;
        }
        clear();
    }
    void clear()
    {
        candidate.store (0); learning.store (false);
        for (auto& t : targets) { t.pending.store (0); t.previous = -1.0f; t.caught = false; t.activeEpoch.store (0); t.seen = 0; }
    }
    void external (int i, float value)
    {
        auto& t = targets[i];
        const auto old = t.reference.load();
        uint32_t bits = 0; std::memcpy (&bits, &value, sizeof (bits));
        // Parameter listeners are serialised by APVTS for each parameter.
        t.reference.store (((old >> 32) + 1) << 32 | bits);
    }
    void receive (int channel, int cc, int value) noexcept
    {
        if (! valid ({ channel, cc }) || value < 0 || value > 127) return;
        if (learning.load())
        {
            int empty = 0;
            candidate.compare_exchange_strong (empty, (channel << 8) | (cc + 1));
            return;
        }
        const int i = routes[(channel - 1) * 120 + cc];
        if (i < 0) return;
        auto& t = targets[i];
        const auto ref = t.reference.load();
        const auto epoch = static_cast<uint32_t> (ref >> 32);
        const auto bits = static_cast<uint32_t> (ref);
        float current = 0; std::memcpy (&current, &bits, sizeof (current));
        if (epoch != t.seen)
        {
            t.seen = epoch; t.previous = -1.0f; t.caught = false;
            t.activeEpoch.store (0); t.relativeValue = current;
        }
        if (modes[i] == Mode::relative)
        {
            // Two's complement: 1..63 increase, 65..127 decrease; 0/64 neutral.
            if (value == 0 || value == 64) return;
            const int delta = value < 64 ? value : value - 128;
            t.relativeValue = std::clamp (t.relativeValue + float (delta) / 127.0f, 0.0f, 1.0f);
            publish (t, epoch, t.relativeValue);
            return;
        }
        const float physical = static_cast<float> (value) / 127.0f;
        if (! t.caught)
            t.caught = std::abs (physical - current) <= 0.5f / 127.0f
                || (t.previous >= 0 && (t.previous - current) * (physical - current) <= 0);
        t.previous = physical;
        if (t.caught) publish (t, epoch, physical);
    }
    bool take (int i, float& value)
    {
        const auto command = targets[i].pending.exchange (0);
        if (command == 0 || (command >> 32) != (targets[i].reference.load() >> 32)) return false;
        const auto bits = static_cast<uint32_t> (command);
        std::memcpy (&value, &bits, sizeof (value));
        return true;
    }
    bool acquired (int i) const { return targets[i].activeEpoch.load() == static_cast<uint32_t> (targets[i].reference.load() >> 32); }
    void beginLearn() { candidate.store (0); learning.store (true); }
    int getCandidate() const { return candidate.load(); }
private:
    struct Target
    {
        std::atomic<uint64_t> reference { uint64_t (1) << 32 }, pending { 0 };
        std::atomic<uint32_t> activeEpoch { 0 };
        bool caught = false;
        uint32_t seen = 0;
        float previous = -1, relativeValue = 0;
    };
    static void publish (Target& t, uint32_t epoch, float value) noexcept
    {
        uint32_t bits = 0; std::memcpy (&bits, &value, sizeof (bits));
        t.activeEpoch.store (epoch);
        t.pending.store ((uint64_t (epoch) << 32) | bits);
    }
    static_assert (std::atomic<uint64_t>::is_always_lock_free);
    std::array<Target, targetCount> targets;
    std::array<Mode, targetCount> modes {};
    std::array<int, 16 * 120> routes;
    std::atomic<bool> learning { false };
    std::atomic<int> candidate { 0 };
};
}
