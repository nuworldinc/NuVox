//==============================================================================
// StandaloneMain.cpp -- v1.1.0 Task 2 (Victor): standalone-only OUTPUT
// (virtual output) selector for the NuVox standalone app.
//
// THIS FILE IS COMPILED ONLY INTO THE STANDALONE TARGET (see CMakeLists:
// target_sources(NuVox_Standalone ...) + JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP=1
// on that target only). It is not part of the shared plugin code, so the
// VST3/AU builds cannot see it and the plugin audio path is untouched.
//
// WHY: UAD Console cannot load VST3 plug-ins. The route for tracking
// through NuVox into a DAW is:
//   NuVox standalone (ASIO) -> Apollo "Virtual" output channels
//   -> UAD Console virtual inputs -> DAW.
// The stock JUCE standalone already CAN select those channels, but only
// buried in Options > Audio/MIDI Settings (the AudioDeviceSelectorComponent
// shows the ASIO device + its output channel pair). This file adds one
// clearly labelled "OUTPUT" button in the standalone window's title bar
// (next to JUCE's own "Options" button) that lists the CURRENT device's
// output channel pairs by the names the ASIO driver itself reports
// (e.g. "Virtual 1 + Virtual 2" on an Apollo), applies the chosen pair to
// the AudioDeviceManager, and persists it through the holder's own
// saveAudioDeviceState() -- the exact same state the stock settings
// dialog saves ("audioSetup" in the app's .settings file), so the choice
// survives restarts and stays consistent with the stock dialog.
//
// MECHANISM: JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP is JUCE's sanctioned
// customisation point (see juce_audio_plugin_client_Standalone.cpp: "You
// can set this flag in your build if you need to specify a different
// standalone JUCEApplication class"). NuVoxStandaloneApp below mirrors
// JUCE's stock StandaloneFilterApp line for line except that it creates
// NuVoxStandaloneWindow (a StandaloneFilterWindow subclass that only
// ADDS the OUTPUT button) instead of the stock window class.
//
// LIMITS (honest):
//  * The channel names and the availability of "Virtual" outputs come
//    entirely from the ASIO driver of the selected device. If the Apollo
//    driver does not expose its Virtual channels as ASIO outputs (driver
//    / Console settings dependent), they cannot appear here -- the
//    Audio/MIDI Settings item in the same menu shows everything the
//    driver offers, which is the ground truth.
//  * The plug-in is stereo: exactly one output PAIR is selectable, and
//    the standalone player maps the plug-in's L/R onto the first two
//    active device output channels, which is the pair chosen here.
//  * Nothing here was testable against real Apollo hardware in the
//    build environment; the code is exercised by compiling/linking the
//    standalone target and by the stock JUCE device flow it reuses.
//==============================================================================

#include <JuceHeader.h>
#include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>

//==============================================================================
class NuVoxStandaloneWindow : public juce::StandaloneFilterWindow
{
public:
    NuVoxStandaloneWindow (const juce::String& title,
                           juce::Colour backgroundColour,
                           std::unique_ptr<juce::StandalonePluginHolder> holder)
        : juce::StandaloneFilterWindow (title, backgroundColour, std::move (holder)),
          outputButton ("OUTPUT")
    {
       #if ! JUCE_IOS && ! JUCE_ANDROID
        addAndMakeVisible (outputButton);
        outputButton.onClick = [this] { showOutputMenu(); };
        outputButton.setTriggeredOnMouseDown (true);
       #endif
    }

    void resized() override
    {
        juce::StandaloneFilterWindow::resized();
       #if ! JUCE_IOS && ! JUCE_ANDROID
        // Title bar, immediately right of JUCE's own Options button
        // (which the base class places at 8,6,60 x titleBarHeight-8).
        outputButton.setBounds (74, 6, 78, getTitleBarHeight() - 8);
       #endif
    }

private:
    juce::TextButton outputButton;

    void showOutputMenu()
    {
        auto* holder = getPluginHolder();
        if (holder == nullptr) return;
        auto& dm = getDeviceManager();
        auto* dev = dm.getCurrentAudioDevice();

        juce::PopupMenu menu;
        menu.addSectionHeader ("Output device: "
                               + (dev != nullptr ? dev->getName()
                                                  : juce::String ("(none selected)")));
        if (dev != nullptr)
        {
            const auto names = dev->getOutputChannelNames();
            juce::AudioDeviceManager::AudioDeviceSetup setup;
            dm.getAudioDeviceSetup (setup);
            int currentFirst = -1;
            for (int i = 0; i <= setup.outputChannels.getHighestBit(); ++i)
                if (setup.outputChannels[i]) { currentFirst = i; break; }

            if (names.isEmpty())
                menu.addItem (900, "(driver exposes no output channels)", false);

            for (int p = 0; p + 1 < names.size(); p += 2)
            {
                juce::String label = names[p] + " + " + names[p + 1];
                if (names[p].containsIgnoreCase ("virtual")
                    || names[p + 1].containsIgnoreCase ("virtual"))
                    label += "   (Apollo Virtual - DAW (Virtual 1/2) input)";
                menu.addItem (100 + p, label, true, currentFirst == p);
            }
        }
        menu.addSeparator();
        menu.addItem (1, "Audio/MIDI Settings...");

        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&outputButton),
                            [this] (int result) { handleOutputMenuResult (result); });
    }

    void handleOutputMenuResult (int result)
    {
        auto* holder = getPluginHolder();
        if (holder == nullptr) return;

        if (result == 1) { holder->showAudioSettingsDialog(); return; }
        if (result < 100) return;

        const int pairFirst = result - 100;
        auto& dm = getDeviceManager();
        juce::AudioDeviceManager::AudioDeviceSetup setup;
        dm.getAudioDeviceSetup (setup);
        setup.outputChannels.clear();
        setup.outputChannels.setBit (pairFirst);
        setup.outputChannels.setBit (pairFirst + 1);
        setup.useDefaultOutputChannels = false;

        const auto err = dm.setAudioDeviceSetup (setup, true);
        if (err.isNotEmpty())
        {
            juce::AlertWindow::showMessageBoxAsync (
                juce::MessageBoxIconType::WarningIcon, "NuVox - Output",
                "Could not set that output pair:\n" + err);
            return;
        }
        // Persist through the holder's own device-state save (the same
        // "audioSetup" settings entry the stock dialog writes on close).
        holder->saveAudioDeviceState();
    }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NuVoxStandaloneWindow)
};

//==============================================================================
// Mirrors JUCE's stock StandaloneFilterApp (same properties storage, same
// holder creation incl. preferred channel configurations); the ONLY
// difference is the window class created in createWindow().
class NuVoxStandaloneApp : public juce::JUCEApplication
{
public:
    NuVoxStandaloneApp()
    {
        juce::PropertiesFile::Options options;
        options.applicationName     = juce::CharPointer_UTF8 (JucePlugin_Name);
        options.filenameSuffix      = ".settings";
        options.osxLibrarySubFolder = "Application Support";
       #if JUCE_LINUX || JUCE_BSD
        options.folderName          = "~/.config";
       #else
        options.folderName          = "";
       #endif
        appProperties.setStorageParameters (options);
    }

    const juce::String getApplicationName() override    { return juce::CharPointer_UTF8 (JucePlugin_Name); }
    const juce::String getApplicationVersion() override { return JucePlugin_VersionString; }
    bool moreThanOneInstanceAllowed() override          { return true; }
    void anotherInstanceStarted (const juce::String&) override {}

    virtual NuVoxStandaloneWindow* createWindow()
    {
        if (juce::Desktop::getInstance().getDisplays().displays.isEmpty())
        {
            jassertfalse; // No displays available, so no window will be created!
            return nullptr;
        }
        return new NuVoxStandaloneWindow (
            getApplicationName(),
            juce::LookAndFeel::getDefaultLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId),
            createPluginHolder());
    }

    virtual std::unique_ptr<juce::StandalonePluginHolder> createPluginHolder()
    {
        constexpr auto autoOpenMidiDevices =
       #if (JUCE_ANDROID || JUCE_IOS) && ! JUCE_DONT_AUTO_OPEN_MIDI_DEVICES_ON_MOBILE
            true;
       #else
            false;
       #endif

       #ifdef JucePlugin_PreferredChannelConfigurations
        constexpr juce::StandalonePluginHolder::PluginInOuts channels[] { JucePlugin_PreferredChannelConfigurations };
        const juce::Array<juce::StandalonePluginHolder::PluginInOuts> channelConfig (channels, juce::numElementsInArray (channels));
       #else
        const juce::Array<juce::StandalonePluginHolder::PluginInOuts> channelConfig;
       #endif

        return std::make_unique<juce::StandalonePluginHolder> (appProperties.getUserSettings(),
                                                               false,
                                                               juce::String{},
                                                               nullptr,
                                                               channelConfig,
                                                               autoOpenMidiDevices);
    }

    void initialise (const juce::String&) override
    {
        mainWindow = juce::rawToUniquePtr (createWindow());
        if (mainWindow != nullptr)
        {
           #if JUCE_STANDALONE_FILTER_WINDOW_USE_KIOSK_MODE
            juce::Desktop::getInstance().setKioskModeComponent (mainWindow.get(), false);
           #endif
            mainWindow->setVisible (true);
        }
        else
        {
            pluginHolder = createPluginHolder();
        }
    }

    void shutdown() override
    {
        pluginHolder = nullptr;
        mainWindow = nullptr;
        appProperties.saveIfNeeded();
    }

    void systemRequestedQuit() override
    {
        if (pluginHolder != nullptr)
            pluginHolder->savePluginState();
        if (mainWindow != nullptr)
            mainWindow->getPluginHolder()->savePluginState();

        if (juce::ModalComponentManager::getInstance()->cancelAllModalComponents())
        {
            juce::Timer::callAfterDelay (100, []()
            {
                if (auto app = juce::JUCEApplicationBase::getInstance())
                    app->systemRequestedQuit();
            });
        }
        else
        {
            quit();
        }
    }

protected:
    juce::ApplicationProperties appProperties;
    std::unique_ptr<juce::StandaloneFilterWindow> mainWindow;

private:
    std::unique_ptr<juce::StandalonePluginHolder> pluginHolder;
};

// Entry point required by JUCE_USE_CUSTOM_PLUGIN_STANDALONE_APP.
juce::JUCEApplicationBase* juce_CreateApplication()
{
    return new NuVoxStandaloneApp();
}
