#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace voxchord
{
// パラメータ ID。保存データとホストのオートメーションがこの文字列を使うので変えない
namespace ParameterIDs
{
    inline constexpr auto voiceCount = "voiceCount";
    inline constexpr auto tune = "tune"; // 表示名は Retune
    inline constexpr auto glide = "glide";
    inline constexpr auto character = "character";
    inline constexpr auto characterMode = "characterMode";
    inline constexpr auto spread = "spread";
    inline constexpr auto dryWet = "dryWet";
    inline constexpr auto outputLevel = "outputLevel";
    inline constexpr auto inputGainDb = "inputGainDb";
    inline constexpr auto inputSource = "inputSource";
    inline constexpr auto leadTuneEnabled = "leadTuneEnabled";
    inline constexpr auto monoOutputEnabled = "monoOutputEnabled";
    inline constexpr auto psolaEnabled = "psolaEnabled"; // 値は使わない。保存データを読めるように残している
}

int characterModeGuiIndexToInternalMode (int guiIndex) noexcept;
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

} // namespace voxchord
