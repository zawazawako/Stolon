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

    // パラメータの値を読む
    float load (const std::atomic<float>* parameter) noexcept
    {
        return parameter->load (std::memory_order_relaxed);
    }
}

VoxChordAudioProcessor::VoxChordAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "VoxChordState", voxchord::createParameterLayout())
{
    // パラメータの値への参照を取得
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

    // UI に出す押鍵を空にする
    for (auto& note : activeMidiNotes)
        note.store (-1, std::memory_order_relaxed);

    // getter は null を確かめない。ID の誤りはここで見つける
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

    // 起動時の自己診断。既定では無効
    #if JUCE_DEBUG
    if constexpr (enableDebugStartupSelfTests)
    {
        voxchord::SimpleChoirEngine::runPitchDetectorSelfTest();
        voxchord::SimpleChoirEngine::runPitchShifterSelfTest();
    }
    #endif
}

// Debug ビルドでは Stolon_dbg と名乗る
const juce::String VoxChordAudioProcessor::getName() const
{
#if VoxChord_DEBUG_PLUGIN_NAME
    return "Stolon_dbg";
#else
    return JucePlugin_Name;
#endif
}

// 以下はホストへの申告。プリセットの切り替えには対応しない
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

    recordMidiInput (midiMessages.getNumEvents()); // 診断

    const int samples = buffer.getNumSamples();
    const int outputChannels = juce::jmin (getTotalNumOutputChannels(), buffer.getNumChannels());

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

        // 診断: 最後に来た MIDI の種類。ここまで来る CC は 120・121・123 だけ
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

    // 出力のピークをメーターへ
    const auto outputLeftPeak = buffer.getMagnitude (0, 0, samples);
    const auto outputRightPeak = outputChannels > 1 ? buffer.getMagnitude (1, 0, samples) : outputLeftPeak;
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

// パラメータを保存データにする
void VoxChordAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto xml = apvts.copyState().createXml())
        copyXmlToBinary (*xml, destData);
}

// 保存データからパラメータを復元する。読み込むたびに stateRevision を増やす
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

// UI の PANIC ボタンから呼ばれる。リセットは次の processBlock の頭で行う
void VoxChordAudioProcessor::panic() noexcept
{
    panicRequested.store (true, std::memory_order_release);
    publishMidiActivity (MidiActivity::panic);
}

// メーターの CLIP 表示を消す
void VoxChordAudioProcessor::clearClipFlags() noexcept
{
    meters.clearClipFlags();
}

// UI に出す押鍵
voxchord::MidiVoiceState::NoteSnapshot VoxChordAudioProcessor::getActiveMidiNotes() const noexcept
{
    voxchord::MidiVoiceState::NoteSnapshot notes {};

    for (int index = 0; index < voxchord::MidiVoiceState::maxVoices; ++index)
        notes[static_cast<size_t> (index)] = activeMidiNotes[static_cast<size_t> (index)].load (std::memory_order_relaxed);

    return notes;
}

VoxChordAudioProcessor::MidiDiagnostics VoxChordAudioProcessor::getMidiDiagnostics() const noexcept
{
    return {
        static_cast<MidiActivity> (midiDiagnostics.lastActivity.load (std::memory_order_relaxed)),
        midiDiagnostics.activityCount.load (std::memory_order_relaxed),
        midiDiagnostics.processBlockCount.load (std::memory_order_relaxed),
        midiDiagnostics.nonEmptyBlockCount.load (std::memory_order_relaxed),
        midiDiagnostics.totalEventCount.load (std::memory_order_relaxed),
        midiDiagnostics.lastBlockEventCount.load (std::memory_order_relaxed)
    };
}

// processBlock が最後に渡した PitchState
voxchord::PitchState VoxChordAudioProcessor::getPitchState() const noexcept
{
    const juce::SpinLock::ScopedLockType lock (publishedPitchStateLock);
    return publishedPitchState;
}

// 以下はパラメータの読み出し。範囲外の値は範囲に収める
int VoxChordAudioProcessor::getVoiceLimit() const noexcept
{
    return juce::jlimit (1, voxchord::MidiVoiceState::maxVoices, juce::roundToInt (load (voiceCountParameter)));
}

float VoxChordAudioProcessor::getDryWet() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, load (dryWetParameter));
}

float VoxChordAudioProcessor::getInputGain() const noexcept
{
    return juce::Decibels::decibelsToGain (load (inputGainParameter));
}

float VoxChordAudioProcessor::getOutputGain() const noexcept
{
    return juce::Decibels::decibelsToGain (load (outputLevelParameter));
}

float VoxChordAudioProcessor::getSpread() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, load (spreadParameter));
}

float VoxChordAudioProcessor::getTune() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, load (tuneParameter));
}

float VoxChordAudioProcessor::getGlide() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, load (glideParameter));
}

float VoxChordAudioProcessor::getCharacter() const noexcept
{
    return juce::jlimit (0.0f, 1.0f, load (characterParameter));
}

// 画面の選択肢の番号をエンジンのモード番号に変換して返す
int VoxChordAudioProcessor::getCharacterMode() const noexcept
{
    return voxchord::characterModeGuiIndexToInternalMode (juce::roundToInt (load (characterModeParameter)));
}

bool VoxChordAudioProcessor::getLeadTuneEnabled() const noexcept
{
    return load (leadTuneEnabledParameter) >= 0.5f;
}

bool VoxChordAudioProcessor::getPsolaEnabled() const noexcept
{
    // 0.6.13 からハーモニーは常に PSOLA。psolaEnabled パラメータは保存データを読めるように残しているだけで、値は使わない
    return true;
}

bool VoxChordAudioProcessor::isPsolaEnabledForUi() const noexcept
{
    return getPsolaEnabled();
}

bool VoxChordAudioProcessor::getMonoOutputEnabled() const noexcept
{
    return load (monoOutputEnabledParameter) >= 0.5f;
}

bool VoxChordAudioProcessor::usesInputSourceSelection() const noexcept
{
    return wrapperType == juce::AudioProcessor::wrapperType_Standalone;
}

VoxChordAudioProcessor::InputSource VoxChordAudioProcessor::getInputSource() const noexcept
{
    return static_cast<InputSource> (juce::jlimit (0, 3, juce::roundToInt (load (inputSourceParameter))));
}

// buffer の指定区間でハーモニーを作り入力を出力で上書きする
// 戻り値はメーター用の入力の最大値
float VoxChordAudioProcessor::processAudioRange (juce::AudioBuffer<float>& buffer,
                                                int startSample, int numSamples) noexcept
{
    // 解放後に呼ばれたら無音を返す
    const int capacity = dryBuffer.getNumSamples();
    if (capacity == 0)
    {
        buffer.clear (startSample, numSamples);
        return 0.0f;
    }

    const int channels = juce::jmin (2, buffer.getNumChannels());
    auto inputPeak = 0.0f;

    // prepareToPlay で伝えられた最大長より長いブロックが来ても、作業バッファの長さずつ処理する
    while (numSamples > 0)
    {
        // 今回の区間と作業バッファのビューを作る
        const int count = juce::jmin (numSamples, capacity);
        juce::AudioBuffer<float> chunk (buffer.getArrayOfWritePointers(), channels, startSample, count);
        juce::AudioBuffer<float> dry (dryBuffer.getArrayOfWritePointers(), 2, count);
        juce::AudioBuffer<float> wet (wetBuffer.getArrayOfWritePointers(), 2, count);
        juce::AudioBuffer<float> lead (tunedLeadBuffer.getArrayOfWritePointers(), 2, count);

        // 入力を dry にコピーして最大値を測る
        copyInputToDryBuffer (chunk, dry);
        inputPeak = juce::jmax (inputPeak, dry.getMagnitude (0, 0, count), dry.getMagnitude (1, 0, count));

        // ハーモニーを作る
        voxchord::RenderSettings settings;
        settings.voiceLimit = getVoiceLimit();
        settings.spread = getSpread();
        settings.tune = getTune();
        settings.glide = getGlide();
        settings.characterMode = getCharacterMode();
        settings.characterAmountRaw = getCharacter();
        characterAmountSmoothed.setTargetValue (settings.characterAmountRaw);
        settings.characterAmountSmoothed = characterAmountSmoothed.skip (count);
        settings.leadTuneEnabled = getLeadTuneEnabled();
        settings.psolaEnabled = getPsolaEnabled();
        choirEngine.render (dry, wet, lead, midiVoices.getActiveNotes(), settings);

        // dry と wet を混ぜて buffer に書き戻す
        mixDryWetToOutput (dry, wet, lead, chunk);

        startSample += count;
        numSamples -= count;
    }

    return inputPeak;
}

// 診断: エンジンの PitchState を UI 用にコピーする。UI が読んでいる最中なら今回は飛ばす
void VoxChordAudioProcessor::publishPitchSnapshot() noexcept
{
    const juce::SpinLock::ScopedTryLockType lock (publishedPitchStateLock);

    if (lock.isLocked())
        publishedPitchState = choirEngine.getPitchState();
}

// 診断: MIDI が届いているかを数える
void VoxChordAudioProcessor::recordMidiInput (int eventCount) noexcept
{
    midiDiagnostics.processBlockCount.fetch_add (1, std::memory_order_relaxed);
    midiDiagnostics.lastBlockEventCount.store (eventCount, std::memory_order_relaxed);

    if (eventCount > 0)
    {
        midiDiagnostics.nonEmptyBlockCount.fetch_add (1, std::memory_order_relaxed);
        midiDiagnostics.totalEventCount.fetch_add (static_cast<uint32_t> (eventCount), std::memory_order_relaxed);
    }
}

// 診断: 最後に来た MIDI の種類を記録する
void VoxChordAudioProcessor::publishMidiActivity (MidiActivity activity) noexcept
{
    midiDiagnostics.lastActivity.store (static_cast<int> (activity), std::memory_order_relaxed);
    midiDiagnostics.activityCount.fetch_add (1, std::memory_order_relaxed);
}

// UI に出す押鍵を更新する
void VoxChordAudioProcessor::publishMidiSnapshot() noexcept
{
    const auto notes = midiVoices.getActiveNotes();

    for (int index = 0; index < voxchord::MidiVoiceState::maxVoices; ++index)
        activeMidiNotes[static_cast<size_t> (index)].store (notes[static_cast<size_t> (index)], std::memory_order_relaxed);
}

// 入力を 1 本選んでゲインをかけ、dry の L と R に書く
void VoxChordAudioProcessor::copyInputToDryBuffer (const juce::AudioBuffer<float>& chunk,
                                                   juce::AudioBuffer<float>& dry) noexcept
{
    const int samples = chunk.getNumSamples();
    const bool hasInput2 = juce::jmin (getTotalNumInputChannels(), chunk.getNumChannels()) > 1;
    const auto source = usesInputSourceSelection() ? getInputSource() : InputSource::input1;

    // 読むチャンネルを決める。Mix 1+2 のときだけ 2 本目も読んで平均する
    const float* input1 = chunk.getReadPointer (0);
    const float* input2 = hasInput2 ? chunk.getReadPointer (1) : input1;
    const float* selected = input1;
    const float* mixedWith = nullptr;

    switch (source)
    {
        case InputSource::autoDetect:
            // この区間で大きいほうの入力を使う
            if (hasInput2 && chunk.getMagnitude (1, 0, samples) > chunk.getMagnitude (0, 0, samples))
                selected = input2;
            break;

        case InputSource::input1:
            break;

        case InputSource::input2:
            selected = input2;
            break;

        case InputSource::mix12:
            if (hasInput2)
                mixedWith = input2;
            break;
    }

    auto* left = dry.getWritePointer (0);
    auto* right = dry.getWritePointer (1);
    inputGainSmoothed.setTargetValue (getInputGain());

    for (int sample = 0; sample < samples; ++sample)
    {
        const float input = mixedWith != nullptr ? (selected[sample] + mixedWith[sample]) * 0.5f
                                                 : selected[sample];

        // NaN や無限大は 0 にして DSP の履歴に入れない
        const float gained = input * inputGainSmoothed.getNextValue();
        left[sample] = std::isfinite (gained) ? gained : 0.0f;
        right[sample] = left[sample];
    }
}

// dry と wet を混ぜ、出力ゲインと Mono Out をかけて chunk に書く
void VoxChordAudioProcessor::mixDryWetToOutput (const juce::AudioBuffer<float>& dry,
                                               const juce::AudioBuffer<float>& wet,
                                               const juce::AudioBuffer<float>& lead,
                                               juce::AudioBuffer<float>& chunk) noexcept
{
    const int samples = chunk.getNumSamples();
    const int outputChannels = juce::jmin (getTotalNumOutputChannels(), chunk.getNumChannels());

    // 書かないチャンネルに入力が残らないように消しておく
    chunk.clear();

    dryWetSmoothed.setTargetValue (getDryWet());
    leadTuneDryMixSmoothed.setTargetValue (getLeadTuneEnabled() ? 1.0f : 0.0f);
    outputGainSmoothed.setTargetValue (getOutputGain());
    monoOutputSmoothed.setTargetValue (getMonoOutputEnabled() ? 1.0f : 0.0f);

    for (int sample = 0; sample < samples; ++sample)
    {
        const auto wetAmount = dryWetSmoothed.getNextValue();
        const auto dryAmount = 1.0f - wetAmount;
        // Lead Tune が有効なら dry を音程を直したリードに置き換える
        const auto leadTuneAmount = leadTuneDryMixSmoothed.getNextValue();
        const auto dryKeep = 1.0f - leadTuneAmount;
        const auto dryLeft = dry.getSample (0, sample) * dryKeep + lead.getSample (0, sample) * leadTuneAmount;
        const auto dryRight = dry.getSample (1, sample) * dryKeep + lead.getSample (1, sample) * leadTuneAmount;

        const auto left = (dryLeft * dryAmount + wet.getSample (0, sample) * wetAmount)
                        * outputGainSmoothed.getNextValue();
        const auto right = (dryRight * dryAmount + wet.getSample (1, sample) * wetAmount)
                         * outputGainSmoothed.getCurrentValue();

        if (outputChannels > 1)
        {
            // Mono Out: L と R をその平均に近づける
            const auto monoAmount = monoOutputSmoothed.getNextValue();
            const auto mono = 0.5f * (left + right);
            chunk.setSample (0, sample, left + (mono - left) * monoAmount);
            chunk.setSample (1, sample, right + (mono - right) * monoAmount);
        }
        else
        {
            // 出力が 1 チャンネルなら L だけを書く。Mono Out のスムーザーは進めておく
            chunk.setSample (0, sample, left);
            monoOutputSmoothed.skip (1);
        }
    }
}

// JUCE がプラグインを作るときに呼ぶ
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxChordAudioProcessor();
}
