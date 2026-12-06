#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace voxchord
{
// 製品名の横のマーク。左から来た 1 本の線が 4 本に分かれる。
// 形はサイズが変わったときだけ作り直す
class StolonGlyph final : public juce::Component
{
public:
    StolonGlyph() { setInterceptsMouseClicks (false, false); }

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    static constexpr int voiceCount = 4;

    void rebuildPaths();

    std::array<juce::Path, voiceCount> voices;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StolonGlyph)
};
} // namespace voxchord
