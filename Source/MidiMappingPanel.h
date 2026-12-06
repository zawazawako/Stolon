#pragma once
#include "StandaloneMidi.h"
#include "UI/LookAndFeel/ElectronicaLookAndFeel.h"

namespace voxchord
{
// Standalone の MIDI Mapping の画面。デバイスを選び、パラメータごとに CC を割り当てる
class MidiMappingPanel final : public juce::Component, private juce::Timer
{
public:
    explicit MidiMappingPanel (StandaloneMidi& m) : midi (m)
    {
        setLookAndFeel (&lookAndFeel);
        addAndMakeVisible (device); addAndMakeVisible (refresh);
        addAndMakeVisible (status);
        status.setFont (juce::FontOptions (13.0f));

        // デバイスの選択。ID 1 は選択なし、2 以降は deviceList の番号 + 2
        device.onChange = [this]
        {
            const auto i = device.getSelectedId() - 2;
            midi.selectDevice (i >= 0 && i < deviceList.size() ? deviceList[i].identifier : juce::String {});
            refreshDevices(); update();
        };
        refresh.onClick = [this] { refreshDevices(); midi.pollDevices(); update(); };

        // パラメータごとの行
        for (int i = 0; i < mapping::targetCount; ++i)
        {
            auto& r = rows[i];
            r.name.setText (mapping::names[i], juce::dontSendNotification);
            r.mode.addItem ("Absolute", 1); r.mode.addItem ("Relative", 2);
            r.mode.setTooltip ("Absolute: position values from knobs/faders.\n"
                               "Relative: increments from encoders.\n"
                               "Match your controller's mode. A mismatch may cause incorrect operation.");
            r.mode.onChange = [this, i] { midi.setMode (i, rows[i].mode.getSelectedId() == 2 ? mapping::Mode::relative : mapping::Mode::pickup); update(); };
            r.learn.setButtonText ("Learn"); r.clear.setButtonText ("Clear");
            for (auto* c : std::array<juce::Component*, 6> { &r.name, &r.channel, &r.cc, &r.mode, &r.learn, &r.clear }) addAndMakeVisible (c);
            r.learn.onClick = [this, i] { if (midi.learningTarget() == i) midi.cancelLearn(); else midi.learn (i); update(); };
            r.clear.onClick = [this, i] { midi.clear (i); update(); };
        }

        refreshDevices(); update(); setSize (780, 380); startTimerHz (10);
    }
    ~MidiMappingPanel() override { midi.cancelLearn(); setLookAndFeel (nullptr); }

    // タイトル・列の見出し・行の背景
    void paint (juce::Graphics& g) override
    {
        g.fillAll (electronica::palette().background);
        g.setColour (electronica::palette().textPrimary); g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
        g.drawText ("MIDI Mapping", 20, 12, 340, 28, juce::Justification::centredLeft);
        g.setColour (electronica::palette().textSecondary); g.setFont (juce::FontOptions (12.0f));
        g.drawText ("PARAMETER", 24, 110, 205, 20, juce::Justification::centredLeft);
        g.drawText ("CHANNEL", 232, 110, 75, 20, juce::Justification::centredLeft);
        g.drawText ("CC", 318, 110, 45, 20, juce::Justification::centredLeft);
        g.drawText ("MODE", 380, 110, 170, 20, juce::Justification::centredLeft);
        for (int i = 0; i < mapping::targetCount; ++i)
        { g.setColour ((i % 2 == 0 ? electronica::palette().panel : electronica::palette().panelTint)); g.fillRoundedRectangle (20.0f, float (134 + 46 * i), float (getWidth() - 40), 42.0f, 5.0f); }
    }

    void resized() override
    {
        device.setBounds (20, 49, getWidth() - 135, 28);
        refresh.setBounds (getWidth() - 105, 49, 85, 28);
        status.setBounds (20, 80, getWidth() - 40, 22);
        for (int i = 0; i < mapping::targetCount; ++i)
        {
            auto& r = rows[i]; const int y = 138 + i * 46;
            r.name.setBounds (24, y, 205, 32); r.channel.setBounds (232, y, 75, 32);
            r.cc.setBounds (318, y, 45, 32); r.mode.setBounds (380, y + 2, 170, 28);
            r.learn.setBounds (getWidth() - 205, y + 2, 92, 28); r.clear.setBounds (getWidth() - 103, y + 2, 75, 28);
        }
    }
private:
    // デバイスの一覧を作り直し、選んでいるデバイスを表示する
    void refreshDevices()
    {
        deviceList = midi.devices(); device.clear (juce::dontSendNotification); device.addItem ("Select port", 1);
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

    // 状態の表示と各行の割り当てを更新する
    void update()
    {
        const auto notice = midi.status();
        status.setText (notice.isEmpty() ? "Enable inputs in Audio/MIDI Settings, then select a port and press Learn." : notice,
                        juce::dontSendNotification);
        for (int i = 0; i < mapping::targetCount; ++i)
        {
            auto& r = rows[i]; const auto b = midi.binding (i); const bool assigned = mapping::valid (b);
            r.channel.setText (assigned ? juce::String (b.channel) : "-", juce::dontSendNotification);
            r.cc.setText (assigned ? juce::String (b.cc) : "-", juce::dontSendNotification);
            r.mode.setSelectedId (b.mode == mapping::Mode::relative ? 2 : 1, juce::dontSendNotification);
            r.mode.setEnabled (midi.selectedDevice().isNotEmpty());

            r.learn.setButtonText (midi.learningTarget() == i ? "Cancel Learn" : "Learn");
            r.learn.setEnabled (midi.isConnected()); r.clear.setEnabled (assigned);
        }
    }

    // 表示を更新し、Learn で CC が届いたら割り当てる。ほかのパラメータと CC が重なるときは確認する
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
                // 確認の間に割り当てやデバイスの構成が変わっていたら何もしない
                if (safe->midi.learnRevision() != revision) return;
                if (result != 0) safe->midi.acceptLearn (true); else safe->midi.cancelLearn();
                safe->update();
            }));
    }

    struct Row { juce::Label name, channel, cc; juce::ComboBox mode; juce::TextButton learn, clear; };
    StandaloneMidi& midi;
    electronica::ElectronicaLookAndFeel lookAndFeel;
    juce::ComboBox device;
    juce::TextButton refresh { "Refresh" };
    juce::Label status;
    juce::TooltipWindow tooltip { this, 700 };
    std::array<Row, mapping::targetCount> rows;
    juce::Array<juce::MidiDeviceInfo> deviceList;
    bool confirming = false;
};
}
