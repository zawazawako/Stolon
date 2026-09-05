#pragma once
#include "StandaloneMidi.h"

namespace voxchord
{
class MidiMappingPanel final : public juce::Component, private juce::Timer
{
public:
    explicit MidiMappingPanel (StandaloneMidi& m) : midi (m)
    {
        addAndMakeVisible (device); addAndMakeVisible (refresh); addAndMakeVisible (retry);
        addAndMakeVisible (status); addAndMakeVisible (hint); addAndMakeVisible (input);
        hint.setText ("Choose the knob input and mode, press Learn, then turn a knob.", juce::dontSendNotification);
        hint.setColour (juce::Label::textColourId, juce::Colour (0xffb8c7bd));
        status.setFont (juce::FontOptions (13.0f));
        device.onChange = [this]
        {
            const auto i = device.getSelectedId() - 2;
            midi.selectDevice (i >= 0 && i < deviceList.size() ? deviceList[i].identifier : juce::String {});
            refreshDevices(); update();
        };
        refresh.onClick = [this] { refreshDevices(); midi.pollDevices(); update(); };
        retry.onClick = [this] { midi.retry(); refreshDevices(); update(); };
        for (int i = 0; i < mapping::targetCount; ++i)
        {
            auto& r = rows[i];
            r.name.setText (mapping::names[i], juce::dontSendNotification);
            r.mode.addItem ("Absolute / Pickup", 1); r.mode.addItem ("Relative (1/127)", 2);
            r.mode.setTooltip ("Relative: 1 increases, 127 decreases. For APC encoders choose Relative.");
            r.pickup.setFont (juce::FontOptions (10.0f));
            r.mode.onChange = [this, i] { midi.setMode (i, rows[i].mode.getSelectedId() == 2 ? mapping::Mode::relative : mapping::Mode::pickup); update(); };
            r.learn.setButtonText ("Learn"); r.clear.setButtonText ("Clear");
            for (auto* c : std::array<juce::Component*, 7> { &r.name, &r.channel, &r.cc, &r.mode, &r.pickup, &r.learn, &r.clear }) addAndMakeVisible (c);
            r.learn.onClick = [this, i] { if (midi.learningTarget() == i) midi.cancelLearn(); else midi.learn (i); update(); };
            r.clear.onClick = [this, i] { midi.clear (i); update(); };
        }
        refreshDevices(); update(); setSize (780, 442); startTimerHz (10);
    }
    ~MidiMappingPanel() override { midi.cancelLearn(); }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff202b25));
        g.setColour (juce::Colour (0xffdce6de)); g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("MIDI Mapping", 20, 12, 340, 28, juce::Justification::centredLeft);
        g.setColour (juce::Colour (0xffaabbaf)); g.setFont (juce::FontOptions (12.0f));
        g.drawText ("PARAMETER", 24, 154, 205, 20, juce::Justification::centredLeft);
        g.drawText ("CHANNEL", 232, 154, 75, 20, juce::Justification::centredLeft);
        g.drawText ("CC", 318, 154, 45, 20, juce::Justification::centredLeft);
        g.drawText ("MODE / STATUS", 380, 154, 170, 20, juce::Justification::centredLeft);
        for (int i = 0; i < mapping::targetCount; ++i)
        { g.setColour (juce::Colour (i % 2 == 0 ? 0xff2c3830 : 0xff263229)); g.fillRoundedRectangle (20.0f, float (178 + 46 * i), float (getWidth() - 40), 42.0f, 5.0f); }
        g.setColour (juce::Colour (0xffaabbaf));
        g.drawText ("7-bit CC only. Notes continue to play voices. Assignments are separate from presets.", 20, 412, getWidth() - 40, 20, juce::Justification::centredLeft);
    }
    void resized() override
    {
        device.setBounds (20, 49, getWidth() - 210, 28);
        refresh.setBounds (getWidth() - 181, 49, 78, 28); retry.setBounds (getWidth() - 95, 49, 75, 28);
        status.setBounds (20, 80, getWidth() - 40, 22); hint.setBounds (20, 105, getWidth() - 40, 23); input.setBounds (20, 128, getWidth() - 40, 22);
        for (int i = 0; i < mapping::targetCount; ++i)
        {
            auto& r = rows[i]; const int y = 182 + i * 46;
            r.name.setBounds (24, y, 205, 32); r.channel.setBounds (232, y, 75, 32);
            r.cc.setBounds (318, y, 45, 32); r.mode.setBounds (380, y, 170, 24); r.pickup.setBounds (380, y + 24, 170, 14);
            r.learn.setBounds (getWidth() - 205, y + 2, 92, 28); r.clear.setBounds (getWidth() - 103, y + 2, 75, 28);
        }
    }
private:
    void refreshDevices()
    {
        deviceList = midi.devices(); device.clear (juce::dontSendNotification); device.addItem ("No mapping device", 1);
        int selected = 1;
        for (int i = 0; i < deviceList.size(); ++i)
        {
            device.addItem (deviceList[i].name, i + 2);
            if (deviceList[i].identifier == midi.selectedDevice()) selected = i + 2;
        }
        if (selected == 1 && midi.selectedDevice().isNotEmpty())
        { device.addItem ("Saved device (disconnected)", deviceList.size() + 2); selected = deviceList.size() + 2; }
        device.setSelectedId (selected, juce::dontSendNotification);
    }
    void update()
    {
        status.setText (midi.status(), juce::dontSendNotification);
        input.setText (midi.inputStatus(), juce::dontSendNotification);
        for (int i = 0; i < mapping::targetCount; ++i)
        {
            auto& r = rows[i]; const auto b = midi.binding (i); const bool assigned = mapping::valid (b);
            r.channel.setText (assigned ? juce::String (b.channel) : "-", juce::dontSendNotification);
            r.cc.setText (assigned ? juce::String (b.cc) : "-", juce::dontSendNotification);
            r.mode.setSelectedId (b.mode == mapping::Mode::relative ? 2 : 1, juce::dontSendNotification);
            r.mode.setEnabled (midi.selectedDevice().isNotEmpty());
            r.pickup.setText (b.mode == mapping::Mode::relative ? "Increment / decrement" : (! assigned ? "" : (midi.acquired (i) ? "Active" : "Waiting for pickup")), juce::dontSendNotification);
            r.learn.setButtonText (midi.learningTarget() == i ? "Cancel Learn" : "Learn");
            r.learn.setEnabled (midi.isConnected()); r.clear.setEnabled (assigned);
        }
    }
    void timerCallback() override
    {
        if (! isShowing()) return;
        update();
        if (midi.candidate() == 0 || midi.learningTarget() < 0 || confirming) return;
        const int other = midi.conflict();
        if (other < 0) { midi.acceptLearn (false); update(); return; }
        confirming = true;
        const auto revision = midi.learnRevision();
        juce::Component::SafePointer<MidiMappingPanel> safe (this);
        juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, "Replace MIDI assignment?",
            juce::String (mapping::names[other]) + " already uses this channel and CC. Replace its assignment?",
            "Replace", "Cancel", this, juce::ModalCallbackFunction::create ([safe, revision] (int result)
            {
                if (! safe) return;
                safe->confirming = false;
                if (safe->midi.learnRevision() != revision) return;
                if (result != 0) safe->midi.acceptLearn (true); else safe->midi.cancelLearn();
                safe->update();
            }));
    }
    struct Row { juce::Label name, channel, cc, pickup; juce::ComboBox mode; juce::TextButton learn, clear; };
    StandaloneMidi& midi;
    juce::ComboBox device;
    juce::TextButton refresh { "Refresh" }, retry { "Retry" };
    juce::Label status, hint, input;
    std::array<Row, mapping::targetCount> rows;
    juce::Array<juce::MidiDeviceInfo> deviceList;
    bool confirming = false;
};
}
