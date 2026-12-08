#pragma once
#include "PluginProcessor.h"
#include "Standalone/MidiMapping.h"
#include <vector>
#include <juce_audio_utils/juce_audio_utils.h>

namespace voxchord
{
// MIDI 入力デバイスとの境界。テストでは実機のいらない実装に差し替える
struct MidiDevices
{
    virtual ~MidiDevices() = default;
    virtual juce::Array<juce::MidiDeviceInfo> list() = 0;
    virtual bool enabled (const juce::String&) = 0;
    virtual void attach (const juce::String&, juce::MidiInputCallback*) = 0;
    // コールバックは AudioDeviceManager と同じく直列に呼ぶこと
    // detach は実行中のコールバックが終わるのを待ってから戻ること
    virtual void detach (const juce::String&, juce::MidiInputCallback*) = 0;
};

// AudioDeviceManager を使う実装
struct ManagedMidiDevices final : MidiDevices
{
    explicit ManagedMidiDevices (juce::AudioDeviceManager& m) : manager (m) {}
    juce::Array<juce::MidiDeviceInfo> list() override { return juce::MidiInput::getAvailableDevices(); }
    bool enabled (const juce::String& id) override { return manager.isMidiInputDeviceEnabled (id); }
    void attach (const juce::String& id, juce::MidiInputCallback* cb) override { manager.addMidiInputDeviceCallback (id, cb); }
    void detach (const juce::String& id, juce::MidiInputCallback* cb) override { manager.removeMidiInputDeviceCallback (id, cb); }
    juce::AudioDeviceManager& manager;
};

// Standalone の MIDI Mapping。デバイスごとの割り当てをファイルに保存し、受け取った CC をパラメータに反映する
// 公開している関数はメッセージスレッドから呼ぶ
class StandaloneMidi final : private juce::AudioProcessorValueTreeState::Listener,
                             private juce::Timer
{
public:
    StandaloneMidi (VoxChordAudioProcessor&, MidiDevices&, juce::File settingsFile, bool runTimer = true);
    ~StandaloneMidi() override;
    void selectDevice (const juce::String& id);
    void pollDevices();
    void pump();
    void rearm();

    // Learn
    void learn (int target);
    void cancelLearn();
    int candidate() const { return core.getCandidate(); } // 受け取った CC。0 ならまだない
    int learningTarget() const { return learnTarget; } // Learn 中のパラメータ。なければ -1
    int conflict() const; // 候補の CC をすでに使っているほかのパラメータ。なければ -1
    bool acceptLearn (bool replace);

    // 選んでいるデバイスの割り当て
    void clear (int target);
    void setMode (int target, mapping::Mode);
    juce::String inputStatus() const;
    mapping::Binding binding (int target) const;
    bool acquired (int target) const { return selectedIndex >= 0 && core.acquired (target, selectedIndex); }

    bool isConnected() const { return connected; }
    const juce::String& selectedDevice() const { return selected; }
    juce::Array<juce::MidiDeviceInfo> devices();
    // 画面に出す接続の状態と保存のエラー
    juce::String status() const
    {
        if (saveError.isEmpty()) return connectionStatus;
        return connectionStatus.isEmpty() ? saveError : connectionStatus + " | " + saveError;
    }
    bool save();
    uint64_t learnRevision() const { return revision; } // 割り当て・Learn・デバイスの構成が変わるたびに増える
private:
    // デバイス 1 つ分の割り当て。id は MIDI 入力の identifier
    struct Profile { juce::String id; std::array<mapping::Binding, mapping::targetCount> bindings {}; };
    Profile* profile();
    const Profile* profile() const;
    void load();
    void detach();
    void attach();
    void configure (bool allDevices = false);
    void parameterChanged (const juce::String&, float) override;

    // プロファイル 1 つ分の MIDI 入力のコールバック。index はプロファイルの番号
    struct Receiver final : juce::MidiInputCallback
    {
        StandaloneMidi* owner = nullptr;
        int index = 0;
        bool attached = false; // デバイスが有効なら true。attach でコールバックを登録する
        std::atomic<uint32_t> lastCC { 0 }; // 最後の CC。(channel << 16) | (cc << 8) | value
        void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;
    };
    void receive (int device, const juce::MidiMessage&);
    void timerCallback() override;
    VoxChordAudioProcessor& processor;
    MidiDevices& deviceAccess;
    juce::File file;
    mapping::Core core;
    std::array<Receiver, mapping::deviceCount> receivers;
    std::array<juce::RangedAudioParameter*, mapping::targetCount> parameters {};
    std::vector<Profile> profiles;
    juce::StringArray activeInputs; // 有効な MIDI 入力の一覧。割り当てのない演奏用の入力も含む
    juce::String selected, connectionStatus { "No mapping device selected" }, saveError;
    bool connected = false;
    int selectedIndex = -1; // 選んでいるデバイスのプロファイルの番号。なければ -1
    int learnTarget = -1;
    uint64_t revision = 0, stateRevision = 0; // stateRevision は最後に見たプロセッサの保存状態の番号
    double nextPoll = 0; // 次にデバイスを確かめる時刻 (ms)
    // pump がパラメータを書いている間だけ this になる。自分の書き込みを外からの変更として扱わないために使う
    static thread_local const StandaloneMidi* writer;
};

// 演奏用の MIDI か。PluginProcessor が扱うノートと CC 120・121・123 だけを通す
// ノブが送る大量の CC や SysEx は演奏用のコレクターに入れない
inline bool isPerformanceMidi (const juce::MidiMessage& message) noexcept
{
    if (message.getRawDataSize() != 3) return false;
    const auto* bytes = message.getRawData();
    const auto type = bytes[0] & 0xf0;
    return type == 0x80 || type == 0x90
        || (type == 0xb0 && (bytes[1] == 120 || bytes[1] == 121 || bytes[1] == 123));
}
}
