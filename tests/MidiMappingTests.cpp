#include "Standalone/MidiMappingPanel.h"
#include <cstdio>
#include <thread>
#include <mutex>
#if defined (_MSC_VER) && defined (_DEBUG)
#include <crtdbg.h>
#endif

namespace
{
int failures = 0;
void check (bool ok, const char* name) { std::printf ("%s %s\n", ok ? "PASS" : "FAIL", name); if (! ok) ++failures; }
bool near (float a, float b) { return std::abs (a - b) < 0.00001f; }
struct FakeDevices final : voxchord::MidiDevices
{
    juce::Array<juce::MidiDeviceInfo> available { juce::MidiDeviceInfo { "Keyboard", "A" }, juce::MidiDeviceInfo { "Other", "B" } };
    juce::StringArray active { "A", "B" };
    bool fail = false;
    int opens = 0, closes = 0;
    std::array<juce::MidiInputCallback*, 2> callbacks {};
    bool hasCallbacks() const { return callbacks[0] != nullptr || callbacks[1] != nullptr; }
    std::mutex dispatch;
    juce::Array<juce::MidiDeviceInfo> list() override { return available; }
    bool enabled (const juce::String& id) override { return active.contains (id); }
    void enable (const juce::String& id, bool on)
    {
        if (on) { ++opens; if (! fail) active.addIfNotAlreadyThere (id); }
        else { ++closes; active.removeString (id); }
    }
    void attach (const juce::String& id, juce::MidiInputCallback* cb) override { std::lock_guard<std::mutex> lock (dispatch); callbacks[id == "A" ? 0 : 1] = cb; }
    void detach (const juce::String& id, juce::MidiInputCallback*) override { std::lock_guard<std::mutex> lock (dispatch); callbacks[id == "A" ? 0 : 1] = nullptr; }
    void send (int cc, int value, int channel = 1, const char* port = "A")
    {
        const auto message = juce::MidiMessage::controllerEvent (channel, cc, value);
        std::lock_guard<std::mutex> lock (dispatch);
        if (auto* callback = callbacks[port[0] == 'A' ? 0 : 1]) callback->handleIncomingMidiMessage (nullptr, message);
    }
};
void coreTests()
{
    using namespace voxchord::mapping;
    Core core; std::array<Binding, targetCount> routes {};
    routes[0] = { 1, 10 }; core.configure (routes); core.external (0, .5f);
    float value = 0;
    core.receive (1, 10, 10); check (! core.take (0, value), "Pickup blocks distant initial CC");
    core.receive (1, 10, 90); core.receive (1, 10, 5);
    check (core.take (0, value) && near (value, 5.0f / 127), "rapid crossing and return survives coalescing");
    core.receive (1, 10, 127); core.external (0, .2f);
    check (! core.take (0, value), "external change invalidates pending command");
    check (! core.acquired (0), "Pickup status immediately reflects external changes");
    core.receive (1, 10, 127); check (! core.take (0, value), "external change resets crossing history");
    core.receive (1, 10, 0); check (core.take (0, value) && value == 0, "crossing reaches low endpoint");
    core.receive (1, 10, 127); check (core.take (0, value) && value == 1, "high endpoint");
    core.receive (2, 10, 0); core.receive (1, 120, 0); core.receive (0, 10, 0); core.receive (1, 10, 128);
    check (! core.take (0, value), "wrong channel and invalid input ignored");
    core.clear(); core.beginLearn(); core.receive (16, 119, 127); core.receive (1, 10, 0);
    check (core.getCandidate() == ((16 << 8) | 120) && ! core.take (0, value), "Learn retains first valid event without parameter change");
    core.configure (routes); core.external (0, .5f); core.receive (1, 10, 0); core.receive (1, 10, 127);
    const auto start = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 1000000; ++i) core.receive (1, 10, i & 127);
    const auto elapsed = juce::Time::getMillisecondCounterHiRes() - start;
    check (core.take (0, value) && near (value, float (999999 & 127) / 127) && ! core.take (0, value), "million-CC flood retains one latest value");
    std::printf ("METRIC core: %.2f ns/event, %.3f ms/million\n", elapsed, elapsed);
}
void relativeTests()
{
    using namespace voxchord::mapping;
    Core core; std::array<Binding, targetCount> bindings {};
    bindings[0] = { 1, 48, Mode::relative }; core.configure (bindings); core.external (0, .5f);
    float value = 0;
    core.receive (1, 48, 1); check (core.take (0, value) && near (value, .5f + 1.0f/127), "relative 1 increases from current value without Pickup");
    core.receive (1, 48, 127); check (core.take (0, value) && near (value, .5f), "relative 127 decreases instead of jumping to maximum");
    core.receive (1, 48, 3); core.receive (1, 48, 125);
    check (core.take (0, value) && near (value, .5f), "relative accelerated increments and decrements cancel");
    for (int i = 0; i < 20; ++i) core.receive (1, 48, 1);
    check (core.take (0, value) && near (value, .5f + 20.0f/127), "coalescing retains all relative rotation steps");
    core.receive (1, 48, 0); core.receive (1, 48, 64);
    check (! core.take (0, value), "relative neutral events do not move value");
    core.receive (1, 48, 1); core.external (0, .25f);
    check (! core.take (0, value), "external edit invalidates queued relative movement");
    core.receive (1, 48, 127); check (core.take (0, value) && near (value, .25f - 1.0f/127), "relative resumes from mouse or preset value");
    for (int i = 0; i < 100000; ++i) core.receive (1, 48, 1);
    check (core.take (0, value) && value == 1, "relative flood clamps at maximum without backlog");
    core.receive (1, 48, 127); check (core.take (0, value) && near (value, 126.0f/127), "reverse direction responds immediately at maximum");
    for (int i = 0; i < 200; ++i) core.receive (1, 48, 127);
    check (core.take (0, value) && value == 0, "relative clamps at minimum");
}
void bind (voxchord::StandaloneMidi& midi, FakeDevices& devices, int target, int cc)
{ midi.learn (target); devices.send (cc, 1, 1, midi.selectedDevice().toRawUTF8()); check (midi.acceptLearn (false), "Learn assignment accepted"); }
void integrationTests (const juce::File& dir)
{
    auto processor = std::make_unique<VoxChordAudioProcessor>();
    FakeDevices devices;
    devices.active.clear(); devices.active.add ("B");
    const auto file = dir.getChildFile ("valid.xml");
    {
        voxchord::StandaloneMidi midi (*processor, devices, file, false);
        check (devices.opens == 0 && midi.selectedDevice().isEmpty(), "initial state does not acquire a MIDI device");
        devices.fail = true; devices.enable ("A", true); midi.selectDevice ("A");
        check (! midi.isConnected() && devices.enabled ("B"), "disabled input stays unavailable without affecting other performance input");
        for (int i = 0; i < 100; ++i) midi.pollDevices();
        check (devices.opens == 1, "no reconnect loop");
        devices.fail = false; devices.enable ("A", true); midi.pollDevices(); check (midi.isConnected(), "enabling input in settings activates mapping");
        for (int i = 0; i < voxchord::mapping::targetCount; ++i)
        {
            auto* p = processor->getValueTreeState().getParameter (voxchord::mapping::ids[i]);
            p->setValueNotifyingHost (.5f); const auto before = p->getValue();
            bind (midi, devices, i, 20 + i); midi.pump();
            check (near (p->getValue(), before), "Learn event does not change tone");
            devices.send (20 + i, 127); midi.pump(); check (near (p->getValue(), before), "mapped parameter waits for Pickup");
            devices.send (20 + i, 0); midi.pump(); check (p->getValue() == 0, "parameter low endpoint");
            devices.send (20 + i, 127); midi.pump(); check (p->getValue() == 1, "parameter high endpoint");
            bool conversion = true;
            for (int cc = 0; cc < 128; ++cc)
            {
                devices.send (20 + i, cc); midi.pump();
                conversion &= near (p->getValue(), p->convertTo0to1 (p->convertFrom0to1 (float (cc) / 127)));
            }
            check (conversion, "all 128 CC values use parameter normalisation and snapping");
        }
        auto* output = processor->getValueTreeState().getParameter ("outputLevel");
        output->setValueNotifyingHost (.5f); devices.send (21, 0); devices.send (21, 127); midi.pump();
        midi.learn (0); midi.cancelLearn(); devices.send (21, 80); midi.pump();
        check (output->getValue() == 1 && ! midi.acquired (1), "Learn/cancel rearms against latest MIDI-updated value");
        midi.learn (1); devices.send (20, 5);
        check (midi.conflict() == 0 && ! midi.acceptLearn (false), "duplicate requires explicit replacement");
        midi.cancelLearn(); check (midi.binding (0).cc == 20 && midi.binding (1).cc == 21, "cancel preserves both assignments");
        midi.learn (1); devices.send (20, 5); check (midi.acceptLearn (true) && midi.binding (0).channel == 0, "confirmed replacement clears previous target");
        bind (midi, devices, 0, 25);
        auto* p = processor->getValueTreeState().getParameter ("inputGainDb");
        p->setValueNotifyingHost (.5f); devices.send (25, 0); devices.send (25, 127); midi.pump();
        juce::MemoryBlock state; processor->getStateInformation (state);
        devices.send (25, 0); processor->setStateInformation (state.getData(), int (state.getSize())); midi.pump();
        check (p->getValue() == 1 && ! midi.acquired (0), "same-value preset re-arms and discards queued CC");
        p->setValueNotifyingHost (.5f); devices.send (25, 0); devices.send (25, 127);
        p->setValueNotifyingHost (.25f); midi.pump();
        check (near (p->getValue(), .25f), "mouse-equivalent APVTS edit wins over queued CC");
        devices.send (25, 0); devices.send (25, 127);
        devices.available.remove (0); midi.pollDevices(); midi.pump();
        check (! midi.isConnected() && near (p->getValue(), .25f) && midi.binding (0).cc == 25, "disconnect clears stale controls and retains mapping");
        devices.enable ("A", false); devices.available.add ({ "Keyboard", "A" }); midi.pollDevices();
        check (! midi.isConnected(), "disabled reappearing input stays disabled");
        devices.enable ("A", true); midi.pollDevices(); midi.pump(); check (midi.isConnected() && near (p->getValue(), .25f), "settings reconnect has no stale events");
        std::atomic<bool> run { true };
        std::thread input ([&] { int n = 0; while (run.load()) devices.send (25, n++ & 127); });
        for (int i = 0; i < 200; ++i) { midi.rearm(); midi.pump(); }
        run.store (false); input.join(); check (midi.isConnected(), "callback detach/rearm concurrent with CC flood");
        {
            voxchord::MidiMappingPanel panel (midi);
            midi.learn (0);
        }
        check (midi.learningTarget() == -1 && midi.binding (0).cc == 25, "closing mapping panel cancels Learn and retains assignments");
        { voxchord::MidiMappingPanel reopened (midi); check (midi.binding (0).cc == 25, "reopening panel retains controller settings"); }
        check (processor->getLatencySamples() == 0, "mapping adds no reported audio latency");
        midi.save();
    }
    check (! devices.hasCallbacks() && devices.enabled ("A") && devices.enabled ("B"), "shutdown removes callbacks without changing active inputs");
    devices.active.add ("A"); const int opens = devices.opens, closes = devices.closes;
    {
        voxchord::StandaloneMidi restored (*processor, devices, file, false);
        check (restored.binding (0).cc == 25 && restored.selectedDevice() == "A", "restart restores stable IDs and mapping");
        check (devices.opens == opens, "already-enabled performance input is not opened twice");
    }
    check (devices.closes == closes && devices.enabled ("A"), "existing performance input remains enabled after mapping closes");
    {
        auto midi = std::make_unique<voxchord::StandaloneMidi> (*processor, devices, file, false);
        std::atomic<bool> run { true };
        std::thread input ([&] { int value = 0; while (run.load()) devices.send (25, value++ & 127); });
        midi.reset(); run.store (false); input.join();
        check (! devices.hasCallbacks(), "destruction waits for in-flight MIDI callback");
    }
    {
        voxchord::StandaloneMidi midi (*processor, devices, file, false);
        devices.available.remove (1); midi.pollDevices();
        check (! midi.isConnected() && devices.enabled ("A"), "unplug detaches mapping without editing input settings");
        devices.enable ("A", false); devices.available.add ({ "Keyboard", "A" }); devices.enable ("A", true); midi.pollDevices();
        check (midi.isConnected(), "settings reconnect restores shared input mapping");
    }
    devices.active.addIfNotAlreadyThere ("A");
    {
        voxchord::StandaloneMidi midi (*processor, devices, file, false);
        const auto before = devices.opens;
        midi.pollDevices();
        check (devices.opens == before && devices.enabled ("B"), "refresh never reopens handles or edits active inputs");
    }
    devices.active.addIfNotAlreadyThere ("A");
    const auto relativeFile = dir.getChildFile ("relative.xml");
    {
        voxchord::StandaloneMidi midi (*processor, devices, relativeFile, false); midi.selectDevice ("A");
        bool allTargets = true;
        for (int i = 0; i < voxchord::mapping::targetCount; ++i)
        {
            auto* p = processor->getValueTreeState().getParameter (voxchord::mapping::ids[i]);
            p->setValueNotifyingHost (.5f); const float initial = p->getValue();
            midi.setMode (i, voxchord::mapping::Mode::relative); bind (midi, devices, i, 48 + i); midi.pump();
            allTargets &= near (p->getValue(), initial);
            for (int tick = 1; tick <= 20; ++tick)
            {
                devices.send (48 + i, 1); midi.pump();
                allTargets &= near (p->getValue(), p->convertTo0to1 (p->convertFrom0to1 (initial + float (tick) / 127)));
            }
            for (int tick = 0; tick < 20; ++tick) devices.send (48 + i, 127);
            midi.pump(); allTargets &= near (p->getValue(), initial);
        }
        check (allTargets, "all five APVTS targets preserve relative increments and Learn does not move tone");
        check (midi.inputStatus().contains ("CC 52"), "received CC is visible for input-port diagnosis");
    }
    {
        voxchord::StandaloneMidi midi (*processor, devices, relativeFile, false);
        check (midi.binding (0).mode == voxchord::mapping::Mode::relative && midi.binding (4).mode == voxchord::mapping::Mode::relative, "relative mode persists across restart");
    }
    const auto bad = dir.getChildFile ("bad.xml"); bad.replaceWithText ("not XML");
    { voxchord::StandaloneMidi midi (*processor, devices, bad, false); check (midi.selectedDevice().isEmpty() && midi.status().contains ("Invalid"), "corrupt XML reported without preventing startup"); }
    bad.replaceWithText ("<MidiMapping version='1' selected='A'><Device id='A'><Binding parameter='inputGainDb' channel='1' cc='oops' mode='pickup'/><Binding parameter='glide' channel='1' cc='10' mode='pickup'/><Binding parameter='outputLevel' channel='17' cc='10' mode='pickup'/><Binding parameter='dryWet' channel='1' cc='119' mode='pickup'/></Device></MidiMapping>");
    { voxchord::StandaloneMidi midi (*processor, devices, bad, false); check (midi.binding (0).channel == 0 && midi.binding (1).channel == 0 && midi.binding (4).cc == 119, "invalid entries ignored while valid binding retained"); }
    bad.replaceWithText (juce::String::repeatedString ("x", 65537));
    { voxchord::StandaloneMidi midi (*processor, devices, bad, false); check (midi.status().contains ("too large"), "oversized settings rejected at file boundary"); }
    bad.replaceWithText ("<!DOCTYPE MidiMapping [<!ENTITY x SYSTEM 'file:///unused'>]><MidiMapping version='1'/>");
    { voxchord::StandaloneMidi midi (*processor, devices, bad, false); check (midi.status().contains ("unsupported"), "settings DTD rejected before entity parsing"); }
    const auto blocked = dir.getChildFile ("not-a-directory"); blocked.replaceWithText ("x");
    { voxchord::StandaloneMidi midi (*processor, devices, blocked.getChildFile ("settings.xml"), false); midi.selectDevice ("A"); check (! midi.save() && midi.isConnected() && midi.status().contains ("Could not save"), "save failure notified without stopping mapping"); }
    check (voxchord::isPerformanceMidi (juce::MidiMessage::noteOn (1, 60, juce::uint8 (100)))
        && voxchord::isPerformanceMidi (juce::MidiMessage::noteOff (1, 60))
        && voxchord::isPerformanceMidi (juce::MidiMessage::controllerEvent (1, 120, 0))
        && voxchord::isPerformanceMidi (juce::MidiMessage::controllerEvent (1, 121, 0))
        && voxchord::isPerformanceMidi (juce::MidiMessage::controllerEvent (1, 123, 0))
        && ! voxchord::isPerformanceMidi (juce::MidiMessage::controllerEvent (1, 25, 0)), "performance notes/reset CC retained and control CC excluded from collector");
}

void performanceOnlyDisconnectTests (const juce::File& dir)
{
    auto processor = std::make_unique<VoxChordAudioProcessor>();
    FakeDevices devices;
    voxchord::StandaloneMidi midi (*processor, devices, dir.getChildFile ("performance-only.xml"), false);
    processor->prepareToPlay (48000, 64);
    juce::AudioBuffer<float> audio (2, 64); audio.clear();
    juce::MidiBuffer notes;
    const auto held = [&] { return processor->getActiveMidiNotes()[0] == 60; };
    const auto press = [&]
    {
        notes.addEvent (juce::MidiMessage::noteOn (1, 60, juce::uint8 (100)), 0);
        processor->processBlock (audio, notes); notes.clear();
    };
    press(); midi.pollDevices(); processor->processBlock (audio, notes);
    check (held(), "unchanged performance-only inputs preserve held notes");
    devices.enable ("A", false); midi.pollDevices(); processor->processBlock (audio, notes);
    check (! held() && devices.enabled ("B"), "unprofiled input disable clears notes without disabling other input");
    devices.enable ("A", true); midi.pollDevices();
    press(); devices.available.remove (0); midi.pollDevices(); processor->processBlock (audio, notes);
    check (! held(), "unprofiled USB disappearance clears notes even if driver still reports enabled");
    devices.available.insert (0, juce::MidiDeviceInfo { "Keyboard", "A" });
    press(); midi.pollDevices(); processor->processBlock (audio, notes);
    check (held(), "reconnection alone does not clear notes on remaining input");
    midi.pollDevices(); processor->processBlock (audio, notes);
    check (held() && midi.selectedDevice().isEmpty(), "no repeated Panic or automatic mapping selection after reconnection");
}
void multipleInputTests (const juce::File& dir)
{
    using namespace voxchord::mapping;
    auto processor = std::make_unique<VoxChordAudioProcessor>();
    FakeDevices devices;
    auto* p = processor->getValueTreeState().getParameter ("inputGainDb");
    const auto file = dir.getChildFile ("multiple.xml");
    {
        voxchord::StandaloneMidi midi (*processor, devices, file, false);
        midi.selectDevice ("A"); midi.setMode (0, Mode::relative); bind (midi, devices, 0, 48);
        processor->prepareToPlay (48000, 64);
        juce::AudioBuffer<float> audio (2, 64); audio.clear(); juce::MidiBuffer notes;
        notes.addEvent (juce::MidiMessage::noteOn (1, 60, juce::uint8 (100)), 0);
        processor->processBlock (audio, notes); notes.clear();
        midi.selectDevice ("B"); midi.setMode (0, Mode::relative); bind (midi, devices, 0, 48);
        processor->processBlock (audio, notes);
        check (processor->getActiveMidiNotes()[0] == 60, "mapping port selection and Learn preserve held performance note");
        check (devices.enabled ("A") && devices.enabled ("B") && devices.opens == 0 && devices.closes == 0,
            "selecting and learning two ports never changes Active MIDI Inputs");
        p->setValueNotifyingHost (.5f);
        devices.send (48, 1); devices.send (48, 1, 1, "B"); midi.pump();
        const auto normalise = [p] (float v) { return p->convertTo0to1 (p->convertFrom0to1 (v)); };
        check (near (p->getValue(), normalise (.5f + 2.0f/127)), "same CC on two devices adds both relative increments to one target");
        devices.send (48, 1); midi.selectDevice ("A"); devices.send (48, 127, 1, "B"); midi.pump();
        check (near (p->getValue(), normalise (.5f + 2.0f/127)), "editor selection preserves pending motion and both device mappings");
        midi.selectDevice ({}); devices.send (48, 1, 1, "B"); midi.pump();
        check (near (p->getValue(), normalise (.5f + 3.0f/127)), "no editor selection still leaves all stored mappings active");
        midi.selectDevice ("B"); midi.learn (1);
        const float before = p->getValue();
        devices.send (48, 1); midi.pump();
        check (midi.candidate() == 0 && p->getValue() > before, "Learn only listens to selected port while other port keeps controlling");
        const float after = p->getValue(); devices.send (49, 127, 1, "B"); midi.pump();
        check (midi.candidate() != 0 && p->getValue() == after, "Learn event on selected port does not alter tone");
        midi.cancelLearn();
        devices.enable ("B", false); midi.pollDevices();
        check (! midi.isConnected() && devices.enabled ("A"), "disabling one port leaves other port active");
        processor->processBlock (audio, notes);
        check (processor->getActiveMidiNotes()[0] == -1, "actual input disable retains Panic recovery for held notes");
        const float remaining = p->getValue(); devices.send (48, 1); midi.pump();
        check (p->getValue() > remaining, "other controller still operates after selected input is disabled");
        devices.enable ("B", true); midi.pollDevices();
        p->setValueNotifyingHost (.5f);
        std::thread a ([&] { for (int i = 0; i < 10000; ++i) { devices.send (48, 1); devices.send (48, 127); } });
        std::thread b ([&] { for (int i = 0; i < 10000; ++i) { devices.send (48, 1, 1, "B"); devices.send (48, 127, 1, "B"); } });
        a.join(); b.join(); midi.pump();
        check (near (p->getValue(), .5f), "two concurrent relative streams lose no increments under manager dispatch serialisation");
        for (const char* id : { "A", "B" }) { midi.selectDevice (id); midi.setMode (0, Mode::pickup); }
        p->setValueNotifyingHost (.5f);
        devices.send (48, 0); devices.send (48, 80); midi.pump();
        midi.learn (1); midi.cancelLearn();
        midi.selectDevice ("A");
        check (midi.acquired (0), "editing Learn on another port preserves acquired absolute controller");
        midi.selectDevice ("B");
        devices.send (48, 0, 1, "B"); midi.pump();
        check (near (p->getValue(), normalise (80.0f/127)), "second absolute controller waits for current value");
        devices.send (48, 100, 1, "B"); midi.pump();
        midi.selectDevice ("A");
        check (! midi.acquired (0) && near (p->getValue(), normalise (100.0f/127)), "other controller takeover rearms first controller Pickup");
        devices.send (48, 81); midi.pump();
        check (near (p->getValue(), normalise (100.0f/127)), "old knob position cannot jump after another controller changed value");
        devices.send (48, 110); midi.pump();
        check (near (p->getValue(), normalise (110.0f/127)), "first controller can pick up new value and take over again");
        midi.selectDevice ("B"); midi.setMode (0, Mode::relative);
        p->setValueNotifyingHost (.5f); midi.save();
    }
    {
        voxchord::StandaloneMidi restored (*processor, devices, file, false);
        devices.send (48, 0); devices.send (48, 127); restored.pump();
        check (p->getValue() == 1, "restart activates non-selected saved device mapping");
        devices.send (48, 127, 1, "B"); restored.pump();
        check (p->getValue() < 1, "restart activates selected relative mapping on same target");
    }
    check (! devices.hasCallbacks() && devices.enabled ("A") && devices.enabled ("B"), "multi-device destruction leaves active inputs unchanged and removes all receivers");
    devices.available.clear();
    {
        voxchord::StandaloneMidi offline (*processor, devices, file, false);
        offline.selectDevice ("A");
        check (offline.selectedDevice() == "A" && offline.binding (0).cc == 48 && ! offline.isConnected(), "disconnected saved profiles remain selectable without device acquisition");
    }
}

#if defined (_MSC_VER) && defined (_DEBUG)
thread_local bool observeAllocations = false;
thread_local int allocations = 0;
int __cdecl allocationHook (int, void*, size_t, int blockType, long, const unsigned char*, int)
{ if (observeAllocations && blockType != _CRT_BLOCK) ++allocations; return 1; }
#endif
void timingTest (const juce::File& dir)
{
    auto processor = std::make_unique<VoxChordAudioProcessor>(); FakeDevices devices;
    voxchord::StandaloneMidi midi (*processor, devices, dir.getChildFile ("timing.xml"));
    midi.selectDevice ("A"); bind (midi, devices, 0, 10);
    auto* p = processor->getValueTreeState().getParameter ("inputGainDb");
    p->setValueNotifyingHost (.5f); devices.send (10, 0); devices.send (10, 127); midi.pump();
   #if defined (_MSC_VER) && defined (_DEBUG)
    const auto previous = _CrtSetAllocHook (allocationHook);
    observeAllocations = true;
    for (int i = 0; i < 10000; ++i) devices.send (10, i & 127);
    observeAllocations = false; _CrtSetAllocHook (previous);
    check (allocations == 0, "MIDI control callback has zero CRT heap operations");
   #endif
    midi.pump();
    const float guiStart = p->getValue();
    juce::DocumentWindow window ("VoxChord Learn Regression", juce::Colours::black, 0);
    auto* panel = new voxchord::MidiMappingPanel (midi);
    window.setContentOwned (panel, true);
    window.setVisible (true);
    for (auto* child : panel->getChildren())
        if (auto* combo = dynamic_cast<juce::ComboBox*> (child))
            if (combo->getNumItems() == 2 && combo->getItemText (1) == "Relative")
            { combo->setSelectedId (2, juce::sendNotificationSync); break; }
    check (midi.binding (0).mode == voxchord::mapping::Mode::relative, "GUI mode selection switches existing binding to Relative");
    for (auto* child : panel->getChildren())
        if (auto* button = dynamic_cast<juce::TextButton*> (child))
            if (button->getButtonText() == "Learn") { button->onClick(); break; }
    devices.send (48, 64);
    check (midi.candidate() != 0 && midi.learningTarget() == 0, "GUI Learn captures a CC before timer confirmation");
    struct Probe final : juce::MultiTimer, juce::AudioProcessorValueTreeState::Listener
    {
        explicit Probe (FakeDevices& d) : devices (d) { delays.reserve (100); }
        FakeDevices& devices;
        double sent = 0;
        int tick = 0;
        std::vector<double> delays;
        void timerCallback (int id) override
        {
            if (id == 2) { juce::MessageManager::getInstance()->stopDispatchLoop(); return; }
            sent = juce::Time::getMillisecondCounterHiRes(); devices.send (48, (++tick & 1) ? 1 : 127);
        }
        void parameterChanged (const juce::String&, float) override
        {
            delays.push_back (juce::Time::getMillisecondCounterHiRes() - sent);
            if (delays.size() >= 100) juce::MessageManager::getInstance()->stopDispatchLoop();
        }
    } probe (devices);
    processor->getValueTreeState().addParameterListener ("inputGainDb", &probe);
    probe.startTimer (1, 11); probe.startTimer (2, 5000);
    juce::MessageManager::getInstance()->runDispatchLoop();
    probe.stopTimer (1); probe.stopTimer (2);
    check (midi.binding (0).cc == 48 && midi.learningTarget() == -1, "visible panel timer completes Learn without calling acceptLearn in the test");
    check (std::abs (p->getValue() - guiStart) < .02f, "GUI-learned relative 1/127 changes remain near current value, not extremes");
    processor->getValueTreeState().removeParameterListener ("inputGainDb", &probe);
    check (probe.delays.size() >= 20, "real JUCE timer delivers control updates on message loop");
    if (! probe.delays.empty())
    {
        std::sort (probe.delays.begin(), probe.delays.end());
        std::printf ("METRIC control receive->APVTS (no hardware): n=%zu median=%.3f p95=%.3f max=%.3f ms\n",
            probe.delays.size(), probe.delays[probe.delays.size()/2], probe.delays[(probe.delays.size()-1)*95/100], probe.delays.back());
    }
}
}
int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("VoxChord-midi-tests", "");
    dir.createDirectory();
    coreTests(); relativeTests(); integrationTests (dir); multipleInputTests (dir); performanceOnlyDisconnectTests (dir); timingTest (dir);
    dir.deleteRecursively();
    std::printf ("Failures: %d\n", failures);
    return failures == 0 ? 0 : 1;
}
