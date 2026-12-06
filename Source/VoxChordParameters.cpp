#include "VoxChordParameters.h"

namespace voxchord
{
namespace
{
    // 値の表示: 0〜1 を % で、dB は小数 1 桁で
    juce::String formatPercent (float value, int)
    {
        return juce::String (juce::roundToInt (value * 100.0f)) + "%";
    }

    juce::String formatDecibels (float value, int)
    {
        return juce::String (value, 1) + " dB";
    }

    juce::AudioParameterFloatAttributes percentAttributes()
    {
        return juce::AudioParameterFloatAttributes()
            .withLabel ("%")
            .withStringFromValueFunction (formatPercent);
    }
}

// Character の選択肢の番号 (0〜3) を、エンジンが使うモード番号 (1〜4) に変える
int characterModeGuiIndexToInternalMode (int guiIndex) noexcept
{
    switch (guiIndex)
    {
        case 0:  return 1; // Warm
        case 1:  return 2; // Bright
        case 2:  return 3; // Vowel
        case 3:  return 4; // Digital
        default: break;
    }

    return juce::jlimit (1, 4, guiIndex + 1);
}

// プラグインのパラメータを登録する
juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    using Layout = juce::AudioProcessorValueTreeState::ParameterLayout;
    using ParameterID = juce::ParameterID;

    Layout layout;

    layout.add (std::make_unique<juce::AudioParameterInt> (
        ParameterID { ParameterIDs::voiceCount, 1 },
        "Voice Count",
        1,
        8,
        4,
        juce::AudioParameterIntAttributes()
            .withStringFromValueFunction ([] (int value, int) { return juce::String (value); })));

    // Retune: Lead Tune が音程を合わせる速さ。1.0 ですぐに合わせる。ID は保存データのために tune のまま
    // ライブでは既定の 1.0 を使うので画面にノブは置かない。ほかの値はホストから設定できる
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        ParameterID { ParameterIDs::tune, 1 },
        "Retune",
        juce::NormalisableRange<float> { 0.0f, 1.0f, 0.01f },
        1.0f,
        percentAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        ParameterID { ParameterIDs::glide, 1 },
        "Glide",
        juce::NormalisableRange<float> { 0.0f, 1.0f, 0.01f },
        0.15f,
        percentAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        ParameterID { ParameterIDs::character, 1 },
        "Character",
        juce::NormalisableRange<float> { 0.0f, 1.0f, 0.01f },
        0.0f,
        percentAttributes()));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        ParameterID { ParameterIDs::characterMode, 1 },
        "Character",
        juce::StringArray { "Warm", "Bright", "Vowel", "Digital" },
        0));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        ParameterID { ParameterIDs::spread, 1 },
        "Spread",
        juce::NormalisableRange<float> { 0.0f, 1.0f, 0.01f },
        0.55f,
        percentAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        ParameterID { ParameterIDs::dryWet, 1 },
        "Dry/Wet",
        juce::NormalisableRange<float> { 0.0f, 1.0f, 0.01f },
        0.50f,
        percentAttributes()));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        ParameterID { ParameterIDs::outputLevel, 1 },
        "Output",
        juce::NormalisableRange<float> { -24.0f, 6.0f, 0.1f },
        -3.0f,
        juce::AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction (formatDecibels)));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        ParameterID { ParameterIDs::inputGainDb, 1 },
        "Input Gain",
        juce::NormalisableRange<float> { -24.0f, 24.0f, 0.1f },
        0.0f,
        juce::AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction (formatDecibels)));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        ParameterID { ParameterIDs::inputSource, 1 },
        "Input Source",
        juce::StringArray { "Auto", "Input 1", "Input 2", "Mix 1+2" },
        0,
        // Standalone でしか使わないので、ホストのオートメーションには出さない
        juce::AudioParameterChoiceAttributes().withAutomatable (false)));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        ParameterID { ParameterIDs::leadTuneEnabled, 1 },
        "Lead Tune",
        false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        ParameterID { ParameterIDs::monoOutputEnabled, 1 },
        "Mono Out",
        false));

    // 以前の PSOLA と Classic の切り替え。0.6.13 からハーモニーは常に PSOLA で、この値は使わない
    // 保存データとセッションを読めるように登録だけ残す。効かない操作をホストに出さないようオートメーションから外す
    layout.add (std::make_unique<juce::AudioParameterBool> (
        ParameterID { ParameterIDs::psolaEnabled, 1 },
        "High Quality",
        true,
        juce::AudioParameterBoolAttributes().withAutomatable (false)));

    return layout;
}

} // namespace voxchord
