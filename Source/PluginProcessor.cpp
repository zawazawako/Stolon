#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <cmath>

namespace
{
    constexpr auto enableDebugStartupSelfTests = false;

    bool isMonoOrStereo (const juce::AudioChannelSet& set)
    {
        return set == juce::AudioChannelSet::mono()
            || set == juce::AudioChannelSet::stereo();
    }
}

VoxChordAudioProcessor::VoxChordAudioProcessor()
    : AudioProcessor (BusesProperties()
        #if ! JucePlugin_IsMidiEffect
         #if ! JucePlugin_IsSynth
          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
         #endif
          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
        #endif
      ),
      apvts (*this, nullptr, "VoxChordState", voxchord::createParameterLayout())
{
    dryWetParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::dryWet);
    voiceCountParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::voiceCount);
    tuneParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::tune);
    glideParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::glide);
    characterParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::character);
    characterModeParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::characterMode);
    spreadParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::spread);
    outputLevelParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::outputLevel);
    inputGainParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::inputGainDb);
    inputSourceParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::inputSource);
    leadTuneEnabledParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::leadTuneEnabled);
    monoOutputEnabledParameter = apvts.getRawParameterValue (voxchord::ParameterIDs::monoOutputEnabled);

    for (auto& note : activeMidiNotes)
        note.store (-1, std::memory_order_relaxed);

    jassert (dryWetParameter != nullptr);
    jassert (voiceCountParameter != nullptr);
    jassert (tuneParameter != nullptr);
    jassert (glideParameter != nullptr);
    jassert (characterParameter != nullptr);
    jassert (characterModeParameter != nullptr);
    jassert (spreadParameter != nullptr);
    jassert (outputLevelParameter != nullptr);
    jassert (inputGainParameter != nullptr);
    jassert (inputSourceParameter != nullptr);
    jassert (leadTuneEnabledParameter != nullptr);
    jassert (monoOutputEnabledParameter != nullptr);

    #if JUCE_DEBUG
    if constexpr (enableDebugStartupSelfTests)
    {
        voxchord::SimpleChoirEngine::runPitchDetectorSelfTest();
        voxchord::SimpleChoirEngine::runPitchShifterSelfTest();
    }
    #endif
}

const juce::String VoxChordAudioProcessor::getName() const
{
#if VoxChord_DEBUG_PLUGIN_NAME
    return "Stolon_dbg";
#else
    return JucePlugin_Name;
#endif
}

bool VoxChordAudioProcessor::acceptsMidi() const
{
    return true;
}

bool VoxChordAudioProcessor::producesMidi() const
{
    return false;
}

bool VoxChordAudioProcessor::isMidiEffect() const
{
    return false;
}

double VoxChordAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int VoxChordAudioProcessor::getNumPrograms()
{
    return 1;
}

int VoxChordAudioProcessor::getCurrentProgram()
{
    return 0;
}

void VoxChordAudioProcessor::setCurrentProgram (int index)
{
    juce::ignoreUnused (index);
}

const juce::String VoxChordAudioProcessor::getProgramName (int index)
{
    juce::ignoreUnused (index);
    return "Default";
}

void VoxChordAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
    juce::ignoreUnused (index, newName);
}

// 再生開始前の初期化
void VoxChordAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // ブロック長は 1 以上にする
    samplesPerBlock = juce::jmax (1, samplesPerBlock);

    // processBlock で使うメモリはここで確保する
    choirEngine.prepare (sampleRate, samplesPerBlock);
    dryBuffer.setSize (2, samplesPerBlock, false, false, true);
    wetBuffer.setSize (2, samplesPerBlock, false, false, true);
    tunedLeadBuffer.setSize (2, samplesPerBlock, false, false, true);

    // スムーザーを現在のパラメータ値で初期化
    dryWetSmoothed.reset (sampleRate, 0.02);
    dryWetSmoothed.setCurrentAndTargetValue (getDryWet());
    leadTuneDryMixSmoothed.reset (sampleRate, 0.012);
    leadTuneDryMixSmoothed.setCurrentAndTargetValue (getLeadTuneEnabled() ? 1.0f : 0.0f);
    characterAmountSmoothed.reset (sampleRate, 0.02);
    characterAmountSmoothed.setCurrentAndTargetValue (getCharacter());
    inputGainSmoothed.reset (sampleRate, 0.02);
    inputGainSmoothed.setCurrentAndTargetValue (getInputGain());
    outputGainSmoothed.reset (sampleRate, 0.02);
    outputGainSmoothed.setCurrentAndTargetValue (getOutputGain());
    monoOutputSmoothed.reset (sampleRate, 0.012);
    monoOutputSmoothed.setCurrentAndTargetValue (getMonoOutputEnabled() ? 1.0f : 0.0f);

    // 押鍵とメーターのリセット
    midiVoices.reset();
    meters.reset();

    // UI とホストへの通知
    publishMidiSnapshot();
    publishPitchSnapshot();
    setLatencySamples (0);
}

// 状態のリセット(メモリは解放しない)
void VoxChordAudioProcessor::reset()
{
    midiVoices.reset();
    choirEngine.reset();
    dryBuffer.clear();
    wetBuffer.clear();
    tunedLeadBuffer.clear();
    meters.reset();

    publishMidiSnapshot();
    publishPitchSnapshot();
}

// 再生停止後にメモリを解放
void VoxChordAudioProcessor::releaseResources()
{
    reset();
    dryBuffer.setSize (0, 0);
    wetBuffer.setSize (0, 0);
    tunedLeadBuffer.setSize (0, 0);
}

// 入力も出力もモノかステレオなら対応する
bool VoxChordAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto input = layouts.getMainInputChannelSet();
    const auto output = layouts.getMainOutputChannelSet();

    return isMonoOrStereo (input) && isMonoOrStereo (output);
}

// 毎ブロック呼ばれるメイン処理
void VoxChordAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                           juce::MidiBuffer& midiMessages)
{
    // この関数を抜けるまで極小な float を 0 に丸める
    juce::ScopedNoDenormals noDenormals;

    // 診断: MIDI 信号が届いているか
    const auto midiEventCount = midiMessages.getNumEvents();
    midiProcessBlockCounter.fetch_add (1, std::memory_order_relaxed);
    midiLastBlockEventCount.store (midiEventCount, std::memory_order_relaxed);

    if (midiEventCount > 0)
    {
        midiNonEmptyBlockCounter.fetch_add (1, std::memory_order_relaxed);
        midiTotalEventCounter.fetch_add (static_cast<uint32_t> (midiEventCount), std::memory_order_relaxed);
    }

    const auto samples = buffer.getNumSamples();
    const auto outputChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels());

    // PANIC が押されたら全体をリセット
    if (panicRequested.exchange (false, std::memory_order_acq_rel))
    {
        reset();

        publishMidiActivity (MidiActivity::panic);
        publishMidiSnapshot();
    }

    // 声部数の上限を超えた声部を止める
    const auto voiceLimit = getVoiceLimit();
    midiVoices.enforceVoiceLimit (voiceLimit);

    int position = 0; // どこまでブロックを処理したか
    auto inputPeak = 0.0f;

    for (const auto metadata : midiMessages)
    {
        // 3 バイトのメッセージだけを扱う。
        // SysEx は MidiMessage にすると確保が起きるので先にバイト列で判定する
        if (metadata.numBytes != 3)
            continue;

        const int type = metadata.data[0] & 0xf0;
        // 0x80=ノートオフ・0x90=ノートオン・0xb0=コントロール
        if (type != 0x80 && type != 0x90 && type != 0xb0)
            continue;

        // データバイトは 0〜127。外れていれば壊れたメッセージ
        if (metadata.data[1] >= 0x80 || metadata.data[2] >= 0x80)
            continue;

        // CC は全音停止 (120)・コントローラーのリセット (121)・全ノートオフ (123) だけ通す
        if (type == 0xb0 && metadata.data[1] != 120
                        && metadata.data[1] != 121 && metadata.data[1] != 123)
            continue;

        // イベントの手前までを今の押鍵のまま処理する
        const auto eventPosition = juce::jlimit (position, samples, metadata.samplePosition);
        const auto rangeInputPeak = processAudioRange (buffer, position, eventPosition - position);
        inputPeak = juce::jmax (inputPeak, rangeInputPeak);
        position = eventPosition;

        const auto message = metadata.getMessage();
        midiVoices.handleMidiMessage (message, voiceLimit); // 押鍵の状態を更新

        // UI の MIDI 表示を更新
        auto activity = MidiActivity::allNotesOff;
        if (message.isNoteOn())
            activity = MidiActivity::noteOn;
        else if (message.isNoteOff())
            activity = MidiActivity::noteOff;

        publishMidiActivity (activity);
    }

    // 最後のイベントからブロックの終わりまでを処理する
    const auto lastRangeInputPeak = processAudioRange (buffer, position, samples - position);
    inputPeak = juce::jmax (inputPeak, lastRangeInputPeak);

    // UI への通知
    publishMidiSnapshot();
    publishPitchSnapshot();

    const auto outputLeftPeak = calculateChannelPeak (buffer, 0, samples);
    const auto outputRightPeak = outputChannels > 1 ? calculateChannelPeak (buffer, 1, samples) : outputLeftPeak;
    meters.publish (inputPeak, outputLeftPeak, outputRightPeak);
}

bool VoxChordAudioProcessor::hasEditor() const
{
    return true;
}

juce::AudioProcessorEditor* VoxChordAudioProcessor::createEditor()
{
    return new VoxChordAudioProcessorEditor (*this);
}

void VoxChordAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

void VoxChordAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
    {
        if (xml->hasTagName (apvts.state.getType()))
        {
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
            stateRevision.fetch_add (1);
        }
    }
}

void VoxChordAudioProcessor::panic() noexcept
{
    panicRequested.store (true, std::memory_order_release);
    publishMidiActivity (MidiActivity::panic);
}

void VoxChordAudioProcessor::clearClipFlags() noexcept
{
    meters.clearClipFlags();
}

voxchord::MidiVoiceState::NoteSnapshot VoxChordAudioProcessor::getActiveMidiNotes() const noexcept
{
    voxchord::MidiVoiceState::NoteSnapshot notes {};

    for (auto index = 0; index < voxchord::MidiVoiceState::maxVoices; ++index)
        notes[static_cast<size_t> (index)] = activeMidiNotes[static_cast<size_t> (index)].load (std::memory_order_relaxed);

    return notes;
}

VoxChordAudioProcessor::MidiActivitySnapshot VoxChordAudioProcessor::getMidiActivitySnapshot() const noexcept
{
    return {
        static_cast<MidiActivity> (lastMidiActivity.load (std::memory_order_relaxed)),
        midiActivityCounter.load (std::memory_order_relaxed)
    };
}

VoxChordAudioProcessor::MidiInputDebugSnapshot VoxChordAudioProcessor::getMidiInputDebugSnapshot() const noexcept
{
    return {
        midiProcessBlockCounter.load (std::memory_order_relaxed),
        midiNonEmptyBlockCounter.load (std::memory_order_relaxed),
        midiTotalEventCounter.load (std::memory_order_relaxed),
        midiLastBlockEventCount.load (std::memory_order_relaxed)
    };
}

int VoxChordAudioProcessor::getCurrentVoiceLimit() const noexcept
{
    return getVoiceLimit();
}

float VoxChordAudioProcessor::getDetectedInputPitchHz() const noexcept
{
    return detectedInputPitchHz.load (std::memory_order_relaxed);
}

voxchord::PitchState VoxChordAudioProcessor::getPitchState() const noexcept
{
    voxchord::PitchState state;
    state.inputRmsDb = inputRmsDb.load (std::memory_order_relaxed);
    state.rawPitchHz = rawPitchHz.load (std::memory_order_relaxed);
    state.correctedPitchHz = correctedPitchHz.load (std::memory_order_relaxed);
    state.displayStablePitchHz = displayStablePitchHz.load (std::memory_order_relaxed);
    state.correctionInputPitchHz = correctionInputPitchHz.load (std::memory_order_relaxed);
    state.stablePitchHz = stablePitchHz.load (std::memory_order_relaxed);
    state.harmonyPitchHz = harmonyPitchHz.load (std::memory_order_relaxed);
    state.tunePitchHz = tunePitchHz.load (std::memory_order_relaxed);
    state.ratioSmoothingCoefficient = ratioSmoothingCoefficient.load (std::memory_order_relaxed);
    state.characterAmountRaw = characterAmountRaw.load (std::memory_order_relaxed);
    state.characterAmountSmoothed = characterAmountSmoothedValue.load (std::memory_order_relaxed);
    state.characterDeltaRms = characterDeltaRms.load (std::memory_order_relaxed);
    state.characterDeltaPeak = characterDeltaPeak.load (std::memory_order_relaxed);
    state.characterDeltaRatioDb = characterDeltaRatioDb.load (std::memory_order_relaxed);
    state.confidence = pitchConfidence.load (std::memory_order_relaxed);
    state.voiced = pitchVoiced.load (std::memory_order_relaxed);
    state.harmonicCorrectionMode = harmonicCorrectionMode.load (std::memory_order_relaxed);
    state.periodic = pitchPeriodic.load (std::memory_order_relaxed);
    state.trackState = trackState.load (std::memory_order_relaxed);
    state.selectedDipValue = selectedDipValue.load (std::memory_order_relaxed);
    state.dPrimeAtHalf = dPrimeAtHalf.load (std::memory_order_relaxed);
    state.dPrimeAtDouble = dPrimeAtDouble.load (std::memory_order_relaxed);
    state.dPrimeAtTriple = dPrimeAtTriple.load (std::memory_order_relaxed);
    state.dPrimeAtPrevious = dPrimeAtPrevious.load (std::memory_order_relaxed);
    state.characterModeRaw = characterModeRaw.load (std::memory_order_relaxed);
    state.characterModeSanitized = characterModeSanitized.load (std::memory_order_relaxed);
    state.windowPitchHz = windowPitchHz.load (std::memory_order_relaxed);
    state.representativeVoiceMidiNote = representativeVoiceMidiNote.load (std::memory_order_relaxed);
    state.representativeGrainWindowSamples = representativeGrainWindowSamples.load (std::memory_order_relaxed);
    state.representativePitchRatioRaw = representativePitchRatioRaw.load (std::memory_order_relaxed);
    state.representativePitchRatioClamped = representativePitchRatioClamped.load (std::memory_order_relaxed);
    state.outputPeriodToWindowRatio = outputPeriodToWindowRatio.load (std::memory_order_relaxed);
    state.ratioClampHitCount = ratioClampHitCount.load (std::memory_order_relaxed);
    state.psolaMarkCount = psolaMarkCount.load (std::memory_order_relaxed);
    state.psolaMarkFallbackCount = psolaMarkFallbackCount.load (std::memory_order_relaxed);
    state.psolaMarkSlipCount = psolaMarkSlipCount.load (std::memory_order_relaxed);
    state.wetZeroCrossingHz = wetZeroCrossingHz.load (std::memory_order_relaxed);
    state.wetZeroCrossingCentsDeviation = wetZeroCrossingCentsDeviation.load (std::memory_order_relaxed);
    state.leadPitchHz = leadPitchHz.load (std::memory_order_relaxed);
    state.leadPitchFast = leadPitchFast.load (std::memory_order_relaxed);
    state.leadTargetHz = leadTargetHz.load (std::memory_order_relaxed);
    return state;
}

voxchord::PitchShifterSelfTestSummary VoxChordAudioProcessor::getPitchShifterSelfTestSummary() const noexcept
{
    return voxchord::SimpleChoirEngine::getPitchShifterSelfTestSummary();
}

bool VoxChordAudioProcessor::isMonoOutputEnabledForUi() const noexcept
{
    return getMonoOutputEnabled();
}

float VoxChordAudioProcessor::calculatePeak (const juce::AudioBuffer<float>& buffer, int channels, int samples) noexcept
{
    auto peak = 0.0f;
    const auto safeChannels = juce::jlimit (0, buffer.getNumChannels(), channels);

    for (auto channel = 0; channel < safeChannels; ++channel)
        peak = juce::jmax (peak, buffer.getMagnitude (channel, 0, samples));

    return peak;
}

float VoxChordAudioProcessor::calculateChannelPeak (const juce::AudioBuffer<float>& buffer, int channel, int samples) noexcept
{
    if (channel < 0 || channel >= buffer.getNumChannels() || samples <= 0)
        return 0.0f;

    return buffer.getMagnitude (channel, 0, samples);
}

int VoxChordAudioProcessor::getVoiceLimit() const noexcept
{
    if (voiceCountParameter == nullptr)
        return voxchord::MidiVoiceState::maxVoices;

    return juce::jlimit (1,
                         voxchord::MidiVoiceState::maxVoices,
                         juce::roundToInt (voiceCountParameter->load (std::memory_order_relaxed)));
}

float VoxChordAudioProcessor::getDryWet() const noexcept
{
    if (dryWetParameter == nullptr)
        return 0.0f;

    return juce::jlimit (0.0f, 1.0f, dryWetParameter->load (std::memory_order_relaxed));
}

float VoxChordAudioProcessor::getInputGain() const noexcept
{
    if (inputGainParameter == nullptr)
        return 1.0f;

    return juce::Decibels::decibelsToGain (inputGainParameter->load (std::memory_order_relaxed));
}

float VoxChordAudioProcessor::getOutputGain() const noexcept
{
    if (outputLevelParameter == nullptr)
        return 1.0f;

    return juce::Decibels::decibelsToGain (outputLevelParameter->load (std::memory_order_relaxed));
}

float VoxChordAudioProcessor::getSpread() const noexcept
{
    if (spreadParameter == nullptr)
        return 0.0f;

    return juce::jlimit (0.0f, 1.0f, spreadParameter->load (std::memory_order_relaxed));
}

float VoxChordAudioProcessor::getTune() const noexcept
{
    if (tuneParameter == nullptr)
        return 1.0f;

    return juce::jlimit (0.0f, 1.0f, tuneParameter->load (std::memory_order_relaxed));
}

float VoxChordAudioProcessor::getGlide() const noexcept
{
    if (glideParameter == nullptr)
        return 0.0f;

    return juce::jlimit (0.0f, 1.0f, glideParameter->load (std::memory_order_relaxed));
}

float VoxChordAudioProcessor::getCharacter() const noexcept
{
    if (characterParameter == nullptr)
        return 0.0f;

    return juce::jlimit (0.0f, 1.0f, characterParameter->load (std::memory_order_relaxed));
}

int VoxChordAudioProcessor::getCharacterModeRaw() const noexcept
{
    if (characterModeParameter == nullptr)
        return 0;

    return juce::roundToInt (characterModeParameter->load (std::memory_order_relaxed));
}

int VoxChordAudioProcessor::getCharacterMode() const noexcept
{
    return voxchord::characterModeGuiIndexToInternalMode (getCharacterModeRaw());
}

bool VoxChordAudioProcessor::getLeadTuneEnabled() const noexcept
{
    if (leadTuneEnabledParameter == nullptr)
        return false;

    return leadTuneEnabledParameter->load (std::memory_order_relaxed) >= 0.5f;
}

bool VoxChordAudioProcessor::getPsolaEnabled() const noexcept
{
    // Since 0.6.13 the harmony always uses the PSOLA engine
    // (directions/2026-12-01-remove-engine-switch.md). The `psolaEnabled`
    // parameter stays registered only so saved states load; its value is
    // ignored. The Classic harmony path is removed in the post-beta refactor.
    return true;
}

bool VoxChordAudioProcessor::isPsolaEnabledForUi() const noexcept
{
    return getPsolaEnabled();
}

bool VoxChordAudioProcessor::getMonoOutputEnabled() const noexcept
{
    if (monoOutputEnabledParameter == nullptr)
        return false;

    return monoOutputEnabledParameter->load (std::memory_order_relaxed) >= 0.5f;
}

bool VoxChordAudioProcessor::usesInputSourceSelection() const noexcept
{
    return wrapperType == juce::AudioProcessor::wrapperType_Standalone;
}

VoxChordAudioProcessor::InputSource VoxChordAudioProcessor::getInputSource() const noexcept
{
    if (inputSourceParameter == nullptr)
        return InputSource::autoDetect;

    const auto index = juce::jlimit (0,
                                     3,
                                     juce::roundToInt (inputSourceParameter->load (std::memory_order_relaxed)));

    return static_cast<InputSource> (index);
}

// buffer の指定区間でハーモニーを作り入力を出力で上書きする
// 戻り値はメーター用の入力の最大値
float VoxChordAudioProcessor::processAudioRange (juce::AudioBuffer<float>& buffer,
                                                int startSample, int numSamples) noexcept
{
    // 解放後に呼ばれたら無音を返す
    const auto capacity = dryBuffer.getNumSamples();
    if (capacity == 0)
    {
        buffer.clear (startSample, numSamples);
        return 0.0f;
    }

    const auto channels = juce::jmin (2, buffer.getNumChannels());
    auto inputPeak = 0.0f;

    // ホストのブロックは予告より長いことがあるので作業バッファの長さずつ処理する
    while (numSamples > 0)
    {
        // 今回の区間と作業バッファのビューを作る
        const auto count = juce::jmin (numSamples, capacity);
        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), channels, startSample, count);
        juce::AudioBuffer<float> dry (dryBuffer.getArrayOfWritePointers(), 2, count);
        juce::AudioBuffer<float> wet (wetBuffer.getArrayOfWritePointers(), 2, count);
        juce::AudioBuffer<float> lead (tunedLeadBuffer.getArrayOfWritePointers(), 2, count);

        // 入力を dry にコピーして最大値を測る
        copyInputToDryBuffer (chunk);
        inputPeak = juce::jmax (inputPeak, calculatePeak (dry, 2, count));

        // ハーモニーを作る
        const auto characterAmountRawValue = getCharacter();
        characterAmountSmoothed.setTargetValue (characterAmountRawValue);
        choirEngine.render (dry, wet, lead, midiVoices.getActiveNotes(), getVoiceLimit(),
                            getSpread(), getTune(), getGlide(), getCharacterMode(),
                            characterAmountRawValue, characterAmountSmoothed.skip (count),
                            getLeadTuneEnabled(), getPsolaEnabled());

        // dry と wet を混ぜて buffer に書き戻す
        mixDryWetToOutput (chunk);

        startSample += count;
        numSamples -= count;
    }

    return inputPeak;
}

void VoxChordAudioProcessor::publishPitchSnapshot() noexcept
{
    const auto pitchState = choirEngine.getPitchState();
    detectedInputPitchHz.store (pitchState.correctionInputPitchHz, std::memory_order_relaxed);
    inputRmsDb.store (pitchState.inputRmsDb, std::memory_order_relaxed);
    rawPitchHz.store (pitchState.rawPitchHz, std::memory_order_relaxed);
    correctedPitchHz.store (pitchState.correctedPitchHz, std::memory_order_relaxed);
    displayStablePitchHz.store (pitchState.displayStablePitchHz, std::memory_order_relaxed);
    correctionInputPitchHz.store (pitchState.correctionInputPitchHz, std::memory_order_relaxed);
    stablePitchHz.store (pitchState.stablePitchHz, std::memory_order_relaxed);
    harmonyPitchHz.store (pitchState.harmonyPitchHz, std::memory_order_relaxed);
    tunePitchHz.store (pitchState.tunePitchHz, std::memory_order_relaxed);
    ratioSmoothingCoefficient.store (pitchState.ratioSmoothingCoefficient, std::memory_order_relaxed);
    characterAmountRaw.store (pitchState.characterAmountRaw, std::memory_order_relaxed);
    characterAmountSmoothedValue.store (pitchState.characterAmountSmoothed, std::memory_order_relaxed);
    characterDeltaRms.store (pitchState.characterDeltaRms, std::memory_order_relaxed);
    characterDeltaPeak.store (pitchState.characterDeltaPeak, std::memory_order_relaxed);
    characterDeltaRatioDb.store (pitchState.characterDeltaRatioDb, std::memory_order_relaxed);
    pitchConfidence.store (pitchState.confidence, std::memory_order_relaxed);
    pitchVoiced.store (pitchState.voiced, std::memory_order_relaxed);
    harmonicCorrectionMode.store (pitchState.harmonicCorrectionMode, std::memory_order_relaxed);
    pitchPeriodic.store (pitchState.periodic, std::memory_order_relaxed);
    trackState.store (pitchState.trackState, std::memory_order_relaxed);
    selectedDipValue.store (pitchState.selectedDipValue, std::memory_order_relaxed);
    dPrimeAtHalf.store (pitchState.dPrimeAtHalf, std::memory_order_relaxed);
    dPrimeAtDouble.store (pitchState.dPrimeAtDouble, std::memory_order_relaxed);
    dPrimeAtTriple.store (pitchState.dPrimeAtTriple, std::memory_order_relaxed);
    dPrimeAtPrevious.store (pitchState.dPrimeAtPrevious, std::memory_order_relaxed);
    characterModeRaw.store (pitchState.characterModeRaw, std::memory_order_relaxed);
    characterModeSanitized.store (pitchState.characterModeSanitized, std::memory_order_relaxed);
    windowPitchHz.store (pitchState.windowPitchHz, std::memory_order_relaxed);
    representativeVoiceMidiNote.store (pitchState.representativeVoiceMidiNote, std::memory_order_relaxed);
    representativeGrainWindowSamples.store (pitchState.representativeGrainWindowSamples, std::memory_order_relaxed);
    representativePitchRatioRaw.store (pitchState.representativePitchRatioRaw, std::memory_order_relaxed);
    representativePitchRatioClamped.store (pitchState.representativePitchRatioClamped, std::memory_order_relaxed);
    outputPeriodToWindowRatio.store (pitchState.outputPeriodToWindowRatio, std::memory_order_relaxed);
    ratioClampHitCount.store (pitchState.ratioClampHitCount, std::memory_order_relaxed);
    psolaMarkCount.store (pitchState.psolaMarkCount, std::memory_order_relaxed);
    psolaMarkFallbackCount.store (pitchState.psolaMarkFallbackCount, std::memory_order_relaxed);
    psolaMarkSlipCount.store (pitchState.psolaMarkSlipCount, std::memory_order_relaxed);
    wetZeroCrossingHz.store (pitchState.wetZeroCrossingHz, std::memory_order_relaxed);
    wetZeroCrossingCentsDeviation.store (pitchState.wetZeroCrossingCentsDeviation, std::memory_order_relaxed);
    leadPitchHz.store (pitchState.leadPitchHz, std::memory_order_relaxed);
    leadPitchFast.store (pitchState.leadPitchFast, std::memory_order_relaxed);
    leadTargetHz.store (pitchState.leadTargetHz, std::memory_order_relaxed);
}

void VoxChordAudioProcessor::publishMidiActivity (MidiActivity activity) noexcept
{
    lastMidiActivity.store (static_cast<int> (activity), std::memory_order_relaxed);
    midiActivityCounter.fetch_add (1, std::memory_order_relaxed);
}

void VoxChordAudioProcessor::publishMidiSnapshot() noexcept
{
    const auto notes = midiVoices.getActiveNotes();

    for (auto index = 0; index < voxchord::MidiVoiceState::maxVoices; ++index)
        activeMidiNotes[static_cast<size_t> (index)].store (notes[static_cast<size_t> (index)], std::memory_order_relaxed);
}

void VoxChordAudioProcessor::copyInputToDryBuffer (const juce::AudioBuffer<float>& buffer) noexcept
{
    const auto samples = buffer.getNumSamples();
    const auto inputChannels = juce::jmin (getTotalNumInputChannels(), buffer.getNumChannels());

    dryBuffer.clear();

    if (samples > dryBuffer.getNumSamples())
        return;

    if (inputChannels == 0)
        return;

    const auto hasCh1 = inputChannels > 1 && buffer.getNumChannels() > 1;
    const auto source = usesInputSourceSelection() ? getInputSource() : InputSource::input1;
    auto autoSelectInput2 = false;

    if (source == InputSource::autoDetect && hasCh1)
    {
        const auto peak0 = buffer.getMagnitude (0, 0, samples);
        const auto peak1 = buffer.getMagnitude (1, 0, samples);
        autoSelectInput2 = peak1 > peak0;
    }

    auto* left = dryBuffer.getWritePointer (0);
    auto* right = dryBuffer.getWritePointer (1);
    inputGainSmoothed.setTargetValue (getInputGain());

    for (auto sample = 0; sample < samples; ++sample)
    {
        const auto input0 = buffer.getSample (0, sample);
        const auto input1 = hasCh1 ? buffer.getSample (1, sample) : input0;
        auto selected = input0;

        switch (source)
        {
            case InputSource::input2:
                selected = input1;
                break;

            case InputSource::mix12:
                selected = hasCh1 ? (input0 + input1) * 0.5f : input0;
                break;

            case InputSource::autoDetect:
                selected = autoSelectInput2 ? input1 : input0;
                break;

            case InputSource::input1:
            default:
                selected = input0;
                break;
        }

        const auto gainedInput = selected * inputGainSmoothed.getNextValue();
        const auto gained = std::isfinite (gainedInput) ? gainedInput : 0.0f;
        left[sample] = gained;
        right[sample] = gained;
    }
}

void VoxChordAudioProcessor::mixDryWetToOutput (juce::AudioBuffer<float>& buffer) noexcept
{
    const auto samples = buffer.getNumSamples();
    const auto outputChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels());

    buffer.clear();

    if (samples > dryBuffer.getNumSamples() || samples > wetBuffer.getNumSamples() || samples > tunedLeadBuffer.getNumSamples())
        return;

    dryWetSmoothed.setTargetValue (getDryWet());
    leadTuneDryMixSmoothed.setTargetValue (getLeadTuneEnabled() ? 1.0f : 0.0f);
    outputGainSmoothed.setTargetValue (getOutputGain());
    monoOutputSmoothed.setTargetValue (getMonoOutputEnabled() ? 1.0f : 0.0f);

    for (auto sample = 0; sample < samples; ++sample)
    {
        const auto wetAmount = dryWetSmoothed.getNextValue();
        const auto dryAmount = 1.0f - wetAmount;
        const auto leadTuneAmount = leadTuneDryMixSmoothed.getNextValue();
        const auto dryLeft = dryBuffer.getSample (0, sample)
                           + (tunedLeadBuffer.getSample (0, sample) - dryBuffer.getSample (0, sample)) * leadTuneAmount;
        const auto dryRight = dryBuffer.getSample (1, sample)
                            + (tunedLeadBuffer.getSample (1, sample) - dryBuffer.getSample (1, sample)) * leadTuneAmount;

        auto left = (dryLeft * dryAmount + wetBuffer.getSample (0, sample) * wetAmount)
                  * outputGainSmoothed.getNextValue();
        auto right = (dryRight * dryAmount + wetBuffer.getSample (1, sample) * wetAmount)
                   * outputGainSmoothed.getCurrentValue();

        if (outputChannels > 1)
        {
            const auto monoAmount = monoOutputSmoothed.getNextValue();
            const auto mono = 0.5f * (left + right);
            left += (mono - left) * monoAmount;
            right += (mono - right) * monoAmount;
        }

        if (outputChannels > 0)
            buffer.setSample (0, sample, left);

        if (outputChannels > 1)
            buffer.setSample (1, sample, right);
        else
        {
            juce::ignoreUnused (right);
            monoOutputSmoothed.skip (1);
        }
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxChordAudioProcessor();
}
