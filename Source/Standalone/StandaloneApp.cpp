// Standalone のアプリ本体。JUCE の標準の Standalone に MIDI Mapping を足したもの
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include "Standalone/MidiMappingPanel.h"

namespace voxchord
{
// MIDI Mapping のウィンドウ。閉じても破棄せずに隠す
struct MappingWindow final : juce::DocumentWindow
{
    explicit MappingWindow (StandaloneMidi& m)
        : DocumentWindow ("Stolon MIDI Mapping", electronica::palette().paper, closeButton), midi (m)
    { setUsingNativeTitleBar (true); setContentOwned (new MidiMappingPanel (m), true); centreWithSize (780, 410); }
    void closeButtonPressed() override { midi.cancelLearn(); setVisible (false); }
    StandaloneMidi& midi;
};

// Standalone のメインウィンドウ
// MIDI 入力を受けて演奏用のメッセージだけをプラグインに渡し、Options に MIDI Mapping を足す
class StandaloneWindow final : public juce::StandaloneFilterWindow, private juce::MidiInputCallback
{
public:
    explicit StandaloneWindow (juce::PropertiesFile& settings)
        : StandaloneFilterWindow ("Stolon", electronica::palette().paper,
                                  std::make_unique<juce::StandalonePluginHolder> (&settings, false)),
          deviceAccess (getDeviceManager())
    {
        // MIDI 入力のコールバックを標準の player から自分に替える
        getDeviceManager().removeMidiInputDeviceCallback ({}, &pluginHolder->player);
        getDeviceManager().addMidiInputDeviceCallback ({}, this);

        midi = std::make_unique<StandaloneMidi> (static_cast<VoxChordAudioProcessor&> (*getAudioProcessor()),
            deviceAccess, settings.getFile().getSiblingFile ("midi-mapping.xml"));

        // 標準の Options ボタンを隠し、自前のボタンに替える。JUCE には標準のボタンを差し替える方法がない
        for (auto* child : getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*> (child))
                if (button->getButtonText() == "Options") button->setVisible (false);
        juce::Component::addAndMakeVisible (options);
        options.onClick = [this] { showOptions(); };
        resized();
    }
    ~StandaloneWindow() override
    {
        mappingWindow.reset();
        midi.reset();
        getDeviceManager().removeMidiInputDeviceCallback ({}, this);
        // pluginHolder は破棄のときに player のコールバックを外すので、登録した状態に戻しておく
        getDeviceManager().addMidiInputDeviceCallback ({}, &pluginHolder->player);
    }
    void resized() override
    {
        StandaloneFilterWindow::resized();
        options.setBounds (8, 6, 72, getTitleBarHeight() - 8);
    }

    // MIDI Mapping のウィンドウを開く。初めて開くときに作る
    void showMapping()
    {
        if (! mappingWindow) mappingWindow = std::make_unique<MappingWindow> (*midi);
        mappingWindow->setVisible (true); mappingWindow->toFront (true);
    }
private:
    // ノブの CC などは渡さず、演奏用のメッセージだけをプラグインに渡す
    void handleIncomingMidiMessage (juce::MidiInput* input, const juce::MidiMessage& message) override
    { if (isPerformanceMidi (message)) pluginHolder->player.handleIncomingMidiMessage (input, message); }

    // Options のメニュー。MIDI Mapping と Reset 以外は標準の処理に任せる
    void showOptions()
    {
        juce::PopupMenu menu;
        menu.addItem (1, "Audio/MIDI Settings..."); menu.addItem (5, "MIDI Mapping...");
        menu.addSeparator(); menu.addItem (2, "Save current state..."); menu.addItem (3, "Load a saved state...");
        menu.addItem (4, "Reset to default state");
        juce::Component::SafePointer<StandaloneWindow> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&options), [safe] (int result)
        {
            if (! safe) return;
            if (result == 5) safe->showMapping();
            else if (result == 4)
            {
                // 標準の Reset はプロセッサを作り直すが、MIDI Mapping がプロセッサを参照している
                // ここではプロセッサはそのままにして、パラメータを既定値に戻す
                safe->pluginHolder->stopPlaying();
                for (auto* p : safe->getAudioProcessor()->getParameters()) p->setValueNotifyingHost (p->getDefaultValue());
                safe->getAudioProcessor()->reset();
                safe->midi->rearm();
                safe->pluginHolder->startPlaying();
            }
            else safe->handleMenuResult (result);
        });
    }
    ManagedMidiDevices deviceAccess;
    juce::TextButton options { "Options" };
    std::unique_ptr<StandaloneMidi> midi;
    std::unique_ptr<MappingWindow> mappingWindow;
};

// JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP で標準のアプリの代わりに使う
class StandaloneApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted (const juce::String&) override {}

    // 起動。--midi-mapping なら MIDI Mapping のウィンドウも開く
    void initialise (const juce::String& commandLine) override
    {
        // タイトルバー、音声の設定、確認の窓も、プラグインの画面と同じ描き方にする
        lookAndFeel = std::make_unique<electronica::ElectronicaLookAndFeel>();
        juce::LookAndFeel::setDefaultLookAndFeel (lookAndFeel.get());

       #if JUCE_DEBUG
        if (commandLine.contains ("--midi-mapping-preview") || commandLine.contains ("--ui-preview"))
        {
            // Debug だけ: 画面の確認用。オーディオも MIDI 入力も使わずにウィンドウだけを開く
            // --midi-mapping-preview は MIDI Mapping の画面、--ui-preview はプラグインの画面
            previewProcessor = std::make_unique<VoxChordAudioProcessor>();
            previewDevices = std::make_unique<PreviewDevices>();
            previewMidi = std::make_unique<StandaloneMidi> (*previewProcessor, *previewDevices,
                juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("VoxChord-mapping-preview", ".xml"));
            previewWindow = std::make_unique<MappingWindow> (*previewMidi);
            if (commandLine.contains ("--ui-preview"))
            {
                previewWindow->setName ("Stolon Preview");
                previewWindow->setContentOwned (previewProcessor->createEditor(), true);
            }
            previewWindow->setVisible (true); return;
        }
       #endif

        // 設定ファイルの名前は改名前の VoxChord のまま。変えると保存した設定が読めなくなる
        juce::PropertiesFile::Options opts;
        opts.applicationName = "VoxChord"; opts.filenameSuffix = ".settings"; opts.osxLibrarySubFolder = "Application Support";
        properties.setStorageParameters (opts);
        window = std::make_unique<StandaloneWindow> (*properties.getUserSettings()); window->setVisible (true);
        if (commandLine.contains ("--midi-mapping")) window->showMapping();
    }
    void shutdown() override
    {
       #if JUCE_DEBUG
        previewWindow.reset(); previewMidi.reset(); previewDevices.reset(); previewProcessor.reset();
       #endif
        window.reset(); properties.saveIfNeeded();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
        lookAndFeel.reset();
    }
    // 終了の前にプラグインの状態を保存する
    void systemRequestedQuit() override
    { if (window) window->pluginHolder->savePluginState(); quit(); }
private:
    std::unique_ptr<electronica::ElectronicaLookAndFeel> lookAndFeel;
    juce::ApplicationProperties properties;
    std::unique_ptr<StandaloneWindow> window;
   #if JUCE_DEBUG
    // 画面の確認用。デバイスがない状態にする
    struct PreviewDevices final : MidiDevices
    {
        juce::Array<juce::MidiDeviceInfo> list() override { return {}; }
        bool enabled (const juce::String&) override { return false; }
        void attach (const juce::String&, juce::MidiInputCallback*) override {}
        void detach (const juce::String&, juce::MidiInputCallback*) override {}
    };
    std::unique_ptr<VoxChordAudioProcessor> previewProcessor;
    std::unique_ptr<PreviewDevices> previewDevices;
    std::unique_ptr<StandaloneMidi> previewMidi;
    std::unique_ptr<MappingWindow> previewWindow;
   #endif
};
}
JUCE_CREATE_APPLICATION_DEFINE (voxchord::StandaloneApp)
