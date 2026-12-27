#pragma once

#include <limits>

#include "../LookAndFeel/ElectronicaLookAndFeel.h"

namespace electronica
{
// ノブの本体。細い軌道の上に値の弧を重ね、動く点と中心からの針で値を示す。
// 部品の大きさは直径より margin だけ大きくする。点が軌道の外へ少しはみ出すため
class Dial final : public juce::Slider
{
public:
    static constexpr int margin = 5;

    Dial();

    // 値の弧の起点。設定しなければ最小値から描く
    void setOrigin (double value);

    void resized() override;
    void paint (juce::Graphics&) override;

private:
    float angleFor (double value);
    juce::Point<float> pointAt (float angle, float radius) const;
    void rebuildValueArc (float angle);

    std::optional<double> origin;

    // 軌道は大きさが、値の弧は値が変わったときだけ作り直す。valueArcAngle が NaN の間は、弧をまだ作っていない
    juce::Path track, valueArc;
    float valueArcAngle = std::numeric_limits<float>::quiet_NaN();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Dial)
};
} // namespace electronica
