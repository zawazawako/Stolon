#include "StandaloneMidi.h"

namespace voxchord
{
thread_local const StandaloneMidi* StandaloneMidi::writer = nullptr;
StandaloneMidi::StandaloneMidi (VoxChordAudioProcessor& p, MidiDevices& d, juce::File f, bool runTimer)
    : processor (p), deviceAccess (d), file (std::move (f))
{
    for (int i = 0; i < mapping::targetCount; ++i)
    {
        parameters[i] = processor.getValueTreeState().getParameter (mapping::ids[i]);
        jassert (parameters[i] != nullptr);
        processor.getValueTreeState().addParameterListener (mapping::ids[i], this);
    }
    stateRevision = processor.getStateRevision();
    for (int i = 0; i < mapping::deviceCount; ++i) { receivers[i].owner = this; receivers[i].index = i; }
    load();
    for (int i = 0; i < int (profiles.size()); ++i)
    {
        core.configure (profiles[i].bindings, i);
        if (profiles[i].id == selected) selectedIndex = i;
    }
    rearm();
    pollDevices();
    if (runTimer) startTimer (5);
}
StandaloneMidi::~StandaloneMidi()
{
    stopTimer();
    detach();
    for (const auto* id : mapping::ids) processor.getValueTreeState().removeParameterListener (id, this);
}
StandaloneMidi::Profile* StandaloneMidi::profile()
{
    for (auto& p : profiles) if (p.id == selected) return &p;
    return nullptr;
}
const StandaloneMidi::Profile* StandaloneMidi::profile() const
{
    for (const auto& p : profiles) if (p.id == selected) return &p;
    return nullptr;
}
void StandaloneMidi::detach()
{
    for (int i = 0; i < int (profiles.size()); ++i)
        if (receivers[i].attached) deviceAccess.detach (profiles[i].id, &receivers[i]);
}
void StandaloneMidi::attach()
{
    for (int i = 0; i < int (profiles.size()); ++i)
        if (receivers[i].attached) deviceAccess.attach (profiles[i].id, &receivers[i]);
}
void StandaloneMidi::configure (bool allDevices)
{
    if (selectedIndex >= 0) core.configure (profile()->bindings, selectedIndex);
    if (allDevices)
    {
        core.clear();
        for (int i = 0; i < mapping::targetCount; ++i) core.external (i, parameters[i]->getValue());
    }
    else if (selectedIndex >= 0)
    {
        std::array<float, mapping::targetCount> actual {};
        for (int i = 0; i < mapping::targetCount; ++i) actual[i] = parameters[i]->getValue();
        core.discardPending (selectedIndex, actual);
    }
    learnTarget = -1;
    ++revision;
}
void StandaloneMidi::selectDevice (const juce::String& id)
{
    if (id == selected) return;
    if (id.length() > 1024) return;
    if (id.isNotEmpty())
    {
        bool present = false;
        for (const auto& d : devices()) if (d.identifier == id) present = true;
        if (! present) return;
        bool known = false;
        for (const auto& p : profiles) if (p.id == id) known = true;
        if (! known && profiles.size() >= 16) { saveError = "Maximum 16 controller profiles reached"; return; }
    }
    detach();
    core.cancelLearn(); learnTarget = -1; ++revision;
    selected = id;
    if (selected.isNotEmpty() && profile() == nullptr) profiles.push_back ({ selected, {} });
    selectedIndex = -1;
    for (int i = 0; i < int (profiles.size()); ++i) if (profiles[i].id == selected) selectedIndex = i;
    attach();
    pollDevices();
    save();
}
juce::Array<juce::MidiDeviceInfo> StandaloneMidi::devices()
{
    auto result = deviceAccess.list();
    for (int i = 0; i < int (profiles.size()); ++i)
    {
        bool present = false;
        for (const auto& d : result) if (d.identifier == profiles[i].id) present = true;
        if (! present) result.add ({ "Saved input " + juce::String (i + 1) + " (disconnected)", profiles[i].id });
    }
    return result;
}
void StandaloneMidi::pollDevices()
{
    const auto available = deviceAccess.list();
    juce::StringArray currentInputs;
    for (const auto& d : available)
        if (deviceAccess.enabled (d.identifier)) currentInputs.add (d.identifier);
    // Keyboards need not have mapping profiles. Observe every active input.
    for (const auto& id : activeInputs)
        if (! currentInputs.contains (id)) { processor.panic(); break; }
    activeInputs = std::move (currentInputs);
    std::array<bool, mapping::deviceCount> enabled {};
    bool changed = false;
    for (int i = 0; i < int (profiles.size()); ++i)
    {
        for (const auto& d : available)
            if (d.identifier == profiles[i].id) enabled[i] = deviceAccess.enabled (d.identifier);
        changed |= enabled[i] != receivers[i].attached;
    }
    if (changed)
    {
        detach();
        configure (true); // discard controls from the previous device set, never reopen a port
        for (int i = 0; i < int (profiles.size()); ++i)
        {

            receivers[i].attached = enabled[i];
            if (! enabled[i]) receivers[i].lastCC.store (0);
        }
        attach();
    }
    connected = selectedIndex >= 0 && enabled[selectedIndex];
    connectionStatus = selected.isEmpty() ? ""
        : connected ? ""
        : "Enable this input in Audio/MIDI Settings";
}
void StandaloneMidi::rearm()
{
    detach();
    configure (true);
    attach();
}
void StandaloneMidi::learn (int target)
{
    if (! connected || target < 0 || target >= mapping::targetCount) return;
    detach(); configure(); learnTarget = target; core.beginLearn (selectedIndex); attach();
}
void StandaloneMidi::cancelLearn() { if (learnTarget >= 0) { detach(); configure(); attach(); } }
int StandaloneMidi::conflict() const
{
    if (learnTarget < 0 || candidate() == 0 || profile() == nullptr) return -1;
    const mapping::Binding source { candidate() >> 8, (candidate() & 255) - 1 };
    for (int i = 0; i < mapping::targetCount; ++i)
        if (i != learnTarget && binding (i).channel == source.channel && binding (i).cc == source.cc) return i;
    return -1;
}
bool StandaloneMidi::acceptLearn (bool replace)
{
    if (learnTarget < 0 || candidate() == 0 || profile() == nullptr) return false;
    const int other = conflict();
    if (other >= 0 && ! replace) return false;
    const mapping::Binding source { candidate() >> 8, (candidate() & 255) - 1 };
    detach();
    if (other >= 0) profile()->bindings[other] = {};
    const auto mode = profile()->bindings[learnTarget].mode;
    profile()->bindings[learnTarget] = { source.channel, source.cc, mode };
    configure(); attach(); save();
    return true;
}
void StandaloneMidi::clear (int target)
{
    if (profile() == nullptr || target < 0 || target >= mapping::targetCount) return;
    detach(); profile()->bindings[target] = {}; configure(); attach(); save();
}
void StandaloneMidi::setMode (int target, mapping::Mode mode)
{
    if (profile() == nullptr || target < 0 || target >= mapping::targetCount) return;
    if (mode == profile()->bindings[target].mode) return;
    detach(); profile()->bindings[target].mode = mode; configure(); attach(); save();
}
juce::String StandaloneMidi::inputStatus() const
{
    const auto value = selectedIndex >= 0 ? receivers[selectedIndex].lastCC.load() : 0;
    if (value == 0) return "No CC received. Knobs may use a different MIDI input from keys.";
    return "Last CC: channel " + juce::String ((value >> 16) & 255)
        + " / CC " + juce::String ((value >> 8) & 255) + " / value " + juce::String (value & 255);
}
mapping::Binding StandaloneMidi::binding (int target) const
{
    return profile() != nullptr ? profile()->bindings[target] : mapping::Binding {};
}
void StandaloneMidi::parameterChanged (const juce::String& id, float)
{
    if (writer == this) return;
    for (int i = 0; i < mapping::targetCount; ++i)
        if (id == mapping::ids[i]) { core.external (i, parameters[i]->getValue()); break; }
}
void StandaloneMidi::Receiver::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& message)
{ owner->receive (index, message); }
void StandaloneMidi::receive (int device, const juce::MidiMessage& message)
{
    if (message.getRawDataSize() != 3) return;
    const auto* data = message.getRawData();
    if ((data[0] & 0xf0) == 0xb0)
    {
        receivers[device].lastCC.store (uint32_t ((data[0] & 15) + 1) << 16 | uint32_t (data[1]) << 8 | data[2]);
        core.receive ((data[0] & 15) + 1, data[1], data[2], device);
    }
}
void StandaloneMidi::pump()
{
    const auto state = processor.getStateRevision();
    if (state != stateRevision) { stateRevision = state; rearm(); }
    for (int i = 0; i < mapping::targetCount; ++i)
    {
        float value = 0;
        if (! core.take (i, value)) continue;
        auto& p = *parameters[i];
        value = p.convertTo0to1 (p.convertFrom0to1 (value));
        if (value == p.getValue()) continue;
        juce::ScopedValueSetter<const StandaloneMidi*> scopedWriter (writer, this);
        p.beginChangeGesture(); p.setValueNotifyingHost (value); p.endChangeGesture();
    }
}
void StandaloneMidi::timerCallback()
{
    const auto now = juce::Time::getMillisecondCounterHiRes();
    if (now >= nextPoll) { nextPoll = now + 1000.0; pollDevices(); }
    pump();
}

void StandaloneMidi::load()
{
    if (! file.existsAsFile()) return;
    if (file.getSize() > 65536) { saveError = "Mapping settings too large; ignored"; return; }
    juce::FileInputStream stream (file);
    juce::MemoryBlock bytes;
    stream.readIntoMemoryBlock (bytes, 65537);
    const auto text = juce::String::fromUTF8 (static_cast<const char*> (bytes.getData()), static_cast<int> (bytes.getSize()));
    if (stream.getStatus().failed() || bytes.getSize() > 65536 || text.containsIgnoreCase ("<!DOCTYPE"))
    { saveError = "Unreadable or unsupported mapping settings; ignored"; return; }
    auto xml = juce::XmlDocument::parse (text);
    if (! xml || ! xml->hasTagName ("MidiMapping") || xml->getStringAttribute ("version") != "1")
    { saveError = "Invalid mapping settings; ignored"; return; }
    selected = xml->getStringAttribute ("selected");
    if (selected.length() > 1024) selected.clear();
    for (auto* item : xml->getChildIterator())
    {
        if (! item->hasTagName ("Device") || profiles.size() >= 16) continue;
        const auto id = item->getStringAttribute ("id");
        if (id.isEmpty() || id.length() > 1024) continue;
        bool duplicate = false;
        for (const auto& p : profiles) if (p.id == id) duplicate = true;
        if (duplicate) continue;
        Profile p { id, {} };
        for (auto* entry : item->getChildIterator())
        {
            const auto mode = entry->getStringAttribute ("mode");
            if (! entry->hasTagName ("Binding") || (mode != "pickup" && mode != "relativeTwosComplement")) continue;
            // Strict integer parsing: malformed text must not silently become CC0.
            const auto ch = entry->getStringAttribute ("channel"), cc = entry->getStringAttribute ("cc");
            if (ch.isEmpty() || cc.isEmpty() || ! ch.containsOnly ("0123456789") || ! cc.containsOnly ("0123456789")
                || ch.length() > 2 || cc.length() > 3) continue;
            mapping::Binding b { ch.getIntValue(), cc.getIntValue(), mode == "pickup" ? mapping::Mode::pickup : mapping::Mode::relative };
            if (! mapping::valid (b)) continue;
            bool occupied = false;
            for (const auto& old : p.bindings) if (old.channel == b.channel && old.cc == b.cc) occupied = true;
            if (occupied) continue;
            for (int i = 0; i < mapping::targetCount; ++i)
                if (entry->getStringAttribute ("parameter") == mapping::ids[i] && p.bindings[i].channel == 0) p.bindings[i] = b;
        }
        profiles.push_back (std::move (p));
    }
    if (selected.isNotEmpty() && profile() == nullptr) selected.clear();
}
bool StandaloneMidi::save()
{
    juce::XmlElement xml ("MidiMapping");
    xml.setAttribute ("version", "1"); xml.setAttribute ("selected", selected);
    for (const auto& p : profiles)
    {
        auto* item = xml.createNewChildElement ("Device"); item->setAttribute ("id", p.id);
        for (int i = 0; i < mapping::targetCount; ++i)
        {
            const auto b = p.bindings[i]; if (! mapping::valid (b)) continue;
            auto* entry = item->createNewChildElement ("Binding");
            entry->setAttribute ("parameter", mapping::ids[i]); entry->setAttribute ("channel", b.channel);
            entry->setAttribute ("cc", b.cc); entry->setAttribute ("mode", b.mode == mapping::Mode::pickup ? "pickup" : "relativeTwosComplement");
        }
    }
    if (xml.toString().getNumBytesAsUTF8() > 65536)
    { saveError = "Mapping settings exceed 64KiB; changes remain active"; return false; }
    juce::TemporaryFile temporary (file);
    const bool ok = file.getParentDirectory().createDirectory().wasOk()
        && xml.writeTo (temporary.getFile()) && temporary.overwriteTargetFileWithTemporary();
    saveError = ok ? juce::String {} : "Could not save mapping settings; changes remain active";
    return ok;
}
}
