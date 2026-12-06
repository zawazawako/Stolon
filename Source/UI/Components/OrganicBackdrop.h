#pragma once

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// 背景の淡い装飾。上部を横切る 3 本の曲線と、隅にかかる 2 つの面。
// Component ではなく、エディタの paint() から呼ぶ。形はウィンドウのサイズが変わったときだけ作り直す
class OrganicBackdrop
{
public:
    // motifSeed で曲線の位置を少しずらせる
    explicit OrganicBackdrop (int motifSeed = 0) : seed (motifSeed) {}

    void rebuild (juce::Rectangle<float> bounds);
    void paint (juce::Graphics&) const;

private:
    int seed;
    std::array<juce::Path, 3> curves;
    std::array<juce::Path, 2> fields;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OrganicBackdrop)
};
} // namespace electronica
