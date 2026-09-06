#pragma once
#include "PluginProcessor.h"
#include "MidiMapping.h"
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>

namespace voxchord
{
// Small device boundary also used by hardware-free lifecycle tests.
struct MidiDevices
{
    virtual ~MidiDevices() = default;
    virtual juce::Array<juce::MidiDeviceInfo> list() = 0;
    virtual bool enabled (const juce::String&) = 0;
    virtual void attach (const juce::String&, juce::MidiInputCallback*) = 0;
    // All callbacks must be serialised, as in AudioDeviceManager.
    // Must wait for any in-flight callback before returning.
    virtual void detach (const juce::String&, juce::MidiInputCallback*) = 0;
};
struct ManagedMidiDevices final : MidiDevices
{
    explicit ManagedMidiDevices (juce::AudioDeviceManager& m) : manager (m) {}
    juce::Array<juce::MidiDeviceInfo> list() override { return juce::MidiInput::getAvailableDevices(); }
    bool enabled (const juce::String& id) override { return manager.isMidiInputDeviceEnabled (id); }
    void attach (const juce::String& id, juce::MidiInputCallback* cb) override { manager.addMidiInputDeviceCallback (id, cb); }
    void detach (const juce::String& id, juce::MidiInputCallback* cb) override { manager.removeMidiInputDeviceCallback (id, cb); }
    juce::AudioDeviceManager& manager;
};

class StandaloneMidi final : private juce::AudioProcessorValueTreeState::Listener,
                             private juce::Timer
{
public:
    StandaloneMidi (VoxChordAudioProcessor&, MidiDevices&, juce::File settingsFile, bool runTimer = true);
    ~StandaloneMidi() override;
    void selectDevice (const juce::String& id);
    void pollDevices();
    void pump();
    void rearm();
    void learn (int target);
    void cancelLearn();
    int candidate() const { return core.getCandidate(); }
    int learningTarget() const { return learnTarget; }
    int conflict() const;
    bool acceptLearn (bool replace);
    void clear (int target);
    void setMode (int target, mapping::Mode);
    juce::String inputStatus() const;
    mapping::Binding binding (int target) const;
    bool acquired (int target) const { return selectedIndex >= 0 && core.acquired (target, selectedIndex); }
    bool isConnected() const { return connected; }
    const juce::String& selectedDevice() const { return selected; }
    juce::Array<juce::MidiDeviceInfo> devices();
    juce::String status() const
    {
        if (saveError.isEmpty()) return connectionStatus;
        return connectionStatus.isEmpty() ? saveError : connectionStatus + " | " + saveError;
    }
    bool save();
    uint64_t learnRevision() const { return revision; }
private:
    struct Profile { juce::String id; std::array<mapping::Binding, mapping::targetCount> bindings {}; };
    Profile* profile();
    const Profile* profile() const;
    void load();
    void detach();
    void attach();
    void configure (bool allDevices = false);
    void parameterChanged (const juce::String&, float) override;
    struct Receiver final : juce::MidiInputCallback
    {
        StandaloneMidi* owner = nullptr;
        int index = 0;
        bool attached = false;
        std::atomic<uint32_t> lastCC { 0 };
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    };
    void receive (int device, const juce::MidiMessage&);
    void timerCallback() override;
    VoxChordAudioProcessor& processor;
    MidiDevices& deviceAccess;
    juce::File file;
    mapping::Core core;
    std::array<Receiver, mapping::deviceCount> receivers;
    std::array<juce::RangedAudioParameter*, mapping::targetCount> parameters {};
    std::vector<Profile> profiles;
    juce::StringArray activeInputs; // Message-thread snapshot, includes performance-only ports.
    juce::String selected, connectionStatus { "No mapping device selected" }, saveError;
    bool connected = false;
    int selectedIndex = -1;
    int learnTarget = -1;
    uint64_t revision = 0, stateRevision = 0;
    double nextPoll = 0;
    static thread_local const StandaloneMidi* writer;
};

// Do not put a CC flood or SysEx in the existing performance collector.
// These are exactly the messages currently handled by PluginProcessor.
inline bool isPerformanceMidi (const juce::MidiMessage& message) noexcept
{
    if (message.getRawDataSize() != 3) return false;
    const auto* bytes = message.getRawData();
    const auto type = bytes[0] & 0xf0;
    return type == 0x80 || type == 0x90
        || (type == 0xb0 && (bytes[1] == 120 || bytes[1] == 121 || bytes[1] == 123));
}
}
