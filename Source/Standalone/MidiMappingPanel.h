#pragma once
#include "Standalone/StandaloneMidi.h"
#include "UI/LookAndFeel/ElectronicaLookAndFeel.h"

namespace voxchord
{
// Standalone の MIDI Mapping の画面。デバイスを選び、パラメータごとに CC を割り当てる
class MidiMappingPanel final : public juce::Component, private juce::Timer
{
public:
    explicit MidiMappingPanel (StandaloneMidi&);
    ~MidiMappingPanel() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    static constexpr int rowTop = 136;
    static constexpr int rowHeight = 44;

    void refreshDevices();
    void update();
    void timerCallback() override;

    struct Row
    {
        juce::Label name, channel, cc;
        juce::ComboBox mode;
        juce::TextButton learn, clear;
    };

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
} // namespace voxchord
