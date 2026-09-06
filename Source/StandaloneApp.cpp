#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#include "MidiMappingPanel.h"

namespace voxchord
{
struct MappingWindow final : juce::DocumentWindow
{
    explicit MappingWindow (StandaloneMidi& m)
        : DocumentWindow ("Stolon MIDI Mapping", electronica::palette().background, closeButton), midi (m)
    { setUsingNativeTitleBar (true); setContentOwned (new MidiMappingPanel (m), true); centreWithSize (780, 410); }
    void closeButtonPressed() override { midi.cancelLearn(); setVisible (false); }
    StandaloneMidi& midi;
};
class StandaloneWindow final : public juce::StandaloneFilterWindow, private juce::MidiInputCallback
{
public:
    explicit StandaloneWindow (juce::PropertiesFile& settings)
        : StandaloneFilterWindow ("Stolon", electronica::palette().background,
                                  std::make_unique<juce::StandalonePluginHolder> (&settings, false)),
          deviceAccess (getDeviceManager())
    {
        setLookAndFeel (&windowLookAndFeel);
        getDeviceManager().removeMidiInputDeviceCallback ({}, &pluginHolder->player);
        getDeviceManager().addMidiInputDeviceCallback ({}, this);
        midi = std::make_unique<StandaloneMidi> (static_cast<VoxChordAudioProcessor&> (*getAudioProcessor()),
            deviceAccess, settings.getFile().getSiblingFile ("midi-mapping.xml"));
        // JUCE has no extension hook for the private stock Options button.
        for (auto* child : getChildren())
            if (auto* button = dynamic_cast<juce::TextButton*> (child))
                if (button->getButtonText() == "Options") button->setVisible (false);
        juce::Component::addAndMakeVisible (options);
        options.onClick = [this] { showOptions(); };
        resized();
    }
    ~StandaloneWindow() override
    {
        setLookAndFeel (nullptr);
        mappingWindow.reset();
        midi.reset();
        getDeviceManager().removeMidiInputDeviceCallback ({}, this);
        // Holder teardown will remove its usual callback; leave its contract intact.
        getDeviceManager().addMidiInputDeviceCallback ({}, &pluginHolder->player);
    }
    void resized() override
    {
        StandaloneFilterWindow::resized();
        options.setBounds (8, 6, 72, getTitleBarHeight() - 8);
    }
    void showMapping()
    {
        if (! mappingWindow) mappingWindow = std::make_unique<MappingWindow> (*midi);
        mappingWindow->setVisible (true); mappingWindow->toFront (true);
    }
private:
    void handleIncomingMidiMessage (juce::MidiInput* input, const juce::MidiMessage& message) override
    { if (isPerformanceMidi (message)) pluginHolder->player.handleIncomingMidiMessage (input, message); }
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
                // Preserve processor identity while the mapping/dialog references it.
                safe->pluginHolder->stopPlaying();
                for (auto* p : safe->getAudioProcessor()->getParameters()) p->setValueNotifyingHost (p->getDefaultValue());
                safe->getAudioProcessor()->reset();
                safe->midi->rearm();
                safe->pluginHolder->startPlaying();
            }
            else safe->handleMenuResult (result);
        });
    }
    electronica::ElectronicaLookAndFeel windowLookAndFeel;
    ManagedMidiDevices deviceAccess;
    juce::TextButton options { "Options" };
    std::unique_ptr<StandaloneMidi> midi;
    std::unique_ptr<MappingWindow> mappingWindow;
};

class StandaloneApp final : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return JucePlugin_Name; }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override { return true; }
    void anotherInstanceStarted (const juce::String&) override {}
    void initialise (const juce::String& commandLine) override
    {
       #if JUCE_DEBUG
        if (commandLine.contains ("--midi-mapping-preview") || commandLine.contains ("--ui-preview"))
        {
            // No audio initialisation or physical MIDI input in UI verification.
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
    }
    void systemRequestedQuit() override
    { if (window) window->pluginHolder->savePluginState(); quit(); }
private:
    juce::ApplicationProperties properties;
    std::unique_ptr<StandaloneWindow> window;
   #if JUCE_DEBUG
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
