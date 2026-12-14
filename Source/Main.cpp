#include <JuceHeader.h>

class PluginEditorWindow : public juce::DocumentWindow
{
public:
    PluginEditorWindow (juce::AudioPluginInstance& plugin)
        : DocumentWindow (plugin.getName(), juce::Colours::darkgrey, DocumentWindow::closeButton)
    {
        setUsingNativeTitleBar (true);
        if (auto* editor = plugin.createEditorIfNeeded())
        {
            setContentOwned (editor, true);
            setResizable (editor->isResizable(), false);
        }
        centreWithSize (getWidth(), getHeight());
        setVisible (true);
    }
    void closeButtonPressed() override { setVisible (false); }
};

class MainComponent : public juce::AudioAppComponent,
                      private juce::Timer
{
public:
    MainComponent()
    {
        juce::addDefaultFormatsToManager (formatManager);

        addAndMakeVisible (selector);
        gainSlider.setRange (0.0, 1.5, 0.01);
        gainSlider.setValue (0.5);
        gainSlider.setTextValueSuffix (" gain");
        addAndMakeVisible (gainSlider);
        infoLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (infoLabel);

        scanButton.onClick = [this] { scanPlugins(); };
        addAndMakeVisible (scanButton);
        addAndMakeVisible (pluginBox);
        loadButton.onClick = [this] { loadSelected(); };
        addAndMakeVisible (loadButton);
        editorButton.onClick = [this] { openEditor(); };
        addAndMakeVisible (editorButton);
        bypassButton.setClickingTogglesState (true);
        addAndMakeVisible (bypassButton);
        statusLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (statusLabel);

        setSize (760, 720);
        setAudioChannels (2, 2);
        startTimerHz (4);
    }

    ~MainComponent() override
    {
        editorWindow = nullptr;
        shutdownAudio();
        plugin = nullptr;
    }

    void prepareToPlay (int samplesPerBlock, double sampleRate) override
    {
        currentBlockSize = samplesPerBlock;
        currentSampleRate = sampleRate;
        if (plugin != nullptr)
        {
            plugin->setPlayConfigDetails (2, 2, sampleRate, samplesPerBlock);
            plugin->prepareToPlay (sampleRate, samplesPerBlock);
        }
    }

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& bufferToFill) override
    {
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr)
        {
            bufferToFill.clearActiveBufferRegion();
            return;
        }
        const auto activeIn  = device->getActiveInputChannels();
        const auto activeOut = device->getActiveOutputChannels();
        const auto maxIn  = activeIn.getHighestBit() + 1;
        const auto maxOut = activeOut.getHighestBit() + 1;
        const float gain = (float) gainSlider.getValue();
        auto& buffer = *bufferToFill.buffer;

        // 入力を出力チャンネルへ揃える（モノラルは複製）
        for (int out = 0; out < maxOut; ++out)
        {
            if (! activeOut[out])
            {
                buffer.clear (out, bufferToFill.startSample, bufferToFill.numSamples);
                continue;
            }
            const int in = juce::jmin (out, juce::jmax (0, maxIn - 1));
            if (activeIn[in])
            {
                if (in != out)
                    buffer.copyFrom (out, bufferToFill.startSample, buffer, in,
                                     bufferToFill.startSample, bufferToFill.numSamples);
            }
            else
            {
                buffer.clear (out, bufferToFill.startSample, bufferToFill.numSamples);
            }
        }

        if (plugin != nullptr && ! bypassButton.getToggleState())
        {
            juce::MidiBuffer midi;
            // プラグイン用に2chのビューを作る
            float* channels[2] = { buffer.getWritePointer (0, bufferToFill.startSample),
                                   buffer.getNumChannels() > 1
                                       ? buffer.getWritePointer (1, bufferToFill.startSample)
                                       : buffer.getWritePointer (0, bufferToFill.startSample) };
            juce::AudioBuffer<float> view (channels, 2, bufferToFill.numSamples);
            plugin->processBlock (view, midi);
        }

        for (int out = 0; out < maxOut; ++out)
            if (activeOut[out])
                buffer.applyGain (out, bufferToFill.startSample, bufferToFill.numSamples, gain);
    }

    void releaseResources() override
    {
        if (plugin != nullptr)
            plugin->releaseResources();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (12);
        infoLabel.setBounds (area.removeFromTop (54));
        gainSlider.setBounds (area.removeFromTop (32));
        auto row = area.removeFromTop (34);
        scanButton.setBounds (row.removeFromLeft (150));
        pluginBox.setBounds (row.removeFromLeft (300));
        loadButton.setBounds (row.removeFromLeft (90));
        editorButton.setBounds (row.removeFromLeft (70));
        bypassButton.setBounds (row);
        statusLabel.setBounds (area.removeFromTop (30));
        selector.setBounds (area);
    }

private:
    void scanPlugins()
    {
        statusLabel.setText (juce::String::fromUTF8 ("スキャン中…（数十秒かかることがあります）"),
                             juce::dontSendNotification);
        knownPlugins.clear();
        for (auto* format : formatManager.getFormats())
        {
            juce::PluginDirectoryScanner scanner (knownPlugins, *format,
                                                  format->getDefaultLocationsToSearch(),
                                                  true, juce::File());
            juce::String name;
            while (scanner.scanNextFile (true, name)) {}
        }
        pluginBox.clear();
        descriptions = knownPlugins.getTypes();
        std::sort (descriptions.begin(), descriptions.end(),
                   [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
                   { return a.name.compareIgnoreCase (b.name) < 0; });
        for (int i = 0; i < descriptions.size(); ++i)
            if (! descriptions[i].isInstrument)
                pluginBox.addItem (descriptions[i].name + " (" + descriptions[i].manufacturerName + ")", i + 1);
        statusLabel.setText (juce::String::fromUTF8 ("スキャン完了: ")
                                 + juce::String (pluginBox.getNumItems())
                                 + juce::String::fromUTF8 (" 個のエフェクト"),
                             juce::dontSendNotification);
    }

    void loadSelected()
    {
        const int id = pluginBox.getSelectedId();
        if (id <= 0 || id > descriptions.size())
            return;
        juce::String error;
        auto instance = formatManager.createPluginInstance (descriptions[id - 1],
                                                            currentSampleRate > 0 ? currentSampleRate : 48000.0,
                                                            currentBlockSize > 0 ? currentBlockSize : 512,
                                                            error);
        if (instance == nullptr)
        {
            statusLabel.setText (juce::String::fromUTF8 ("読み込み失敗: ") + error,
                                 juce::dontSendNotification);
            return;
        }
        editorWindow = nullptr;
        plugin = std::move (instance);
        plugin->setPlayConfigDetails (2, 2,
                                      currentSampleRate > 0 ? currentSampleRate : 48000.0,
                                      currentBlockSize > 0 ? currentBlockSize : 512);
        plugin->prepareToPlay (currentSampleRate > 0 ? currentSampleRate : 48000.0,
                               currentBlockSize > 0 ? currentBlockSize : 512);
        const int lat = plugin->getLatencySamples();
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        statusLabel.setText (plugin->getName()
                                 + juce::String::fromUTF8 (" 読み込み完了 / プラグイン遅延 ")
                                 + juce::String (lat) + " samples ("
                                 + juce::String (lat * 1000.0 / sr, 2) + "ms)",
                             juce::dontSendNotification);
    }

    void openEditor()
    {
        if (plugin == nullptr)
            return;
        editorWindow = std::make_unique<PluginEditorWindow> (*plugin);
    }

    void timerCallback() override
    {
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr)
        {
            infoLabel.setText (juce::String::fromUTF8 ("デバイス未選択"), juce::dontSendNotification);
            return;
        }
        const double sr = device->getCurrentSampleRate();
        const int inLat  = device->getInputLatencyInSamples();
        const int outLat = device->getOutputLatencyInSamples();
        const int plugLat = (plugin != nullptr && ! bypassButton.getToggleState())
                                ? plugin->getLatencySamples() : 0;
        const double inMs  = sr > 0 ? inLat  * 1000.0 / sr : 0.0;
        const double outMs = sr > 0 ? outLat * 1000.0 / sr : 0.0;
        const double plugMs = sr > 0 ? plugLat * 1000.0 / sr : 0.0;
        infoLabel.setText (device->getTypeName() + " / " + device->getName()
                           + "  " + juce::String (sr, 0) + "Hz  buffer "
                           + juce::String (device->getCurrentBufferSizeSamples())
                           + juce::String::fromUTF8 ("\n入力遅延 ") + juce::String (inLat) + " samples ("
                           + juce::String (inMs, 2) + juce::String::fromUTF8 ("ms) / 出力遅延 ")
                           + juce::String (outLat) + " samples ("
                           + juce::String (outMs, 2) + juce::String::fromUTF8 ("ms) / プラグイン ")
                           + juce::String (plugMs, 2) + juce::String::fromUTF8 ("ms / 合計 ")
                           + juce::String (inMs + outMs + plugMs, 2) + "ms",
                           juce::dontSendNotification);
    }

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    juce::Array<juce::PluginDescription> descriptions;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<PluginEditorWindow> editorWindow;
    double currentSampleRate = 0.0;
    int currentBlockSize = 0;

    juce::AudioDeviceSelectorComponent selector { deviceManager, 0, 2, 0, 2, false, false, false, false };
    juce::Slider gainSlider;
    juce::Label infoLabel;
    juce::TextButton scanButton { juce::String::fromUTF8 ("VST3をスキャン") };
    juce::ComboBox pluginBox;
    juce::TextButton loadButton { juce::String::fromUTF8 ("読み込む") };
    juce::TextButton editorButton { juce::String::fromUTF8 ("開く") };
    juce::TextButton bypassButton { juce::String::fromUTF8 ("バイパス") };
    juce::Label statusLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

class LatencyProbeApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "LatencyProbe"; }
    const juce::String getApplicationVersion() override { return "0.2.0"; }
    void initialise (const juce::String&) override
    {
        mainWindow.reset (new MainWindow (getApplicationName()));
    }
    void shutdown() override { mainWindow = nullptr; }

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::String name)
            : DocumentWindow (name, juce::Colours::darkgrey, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setResizable (true, false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

    std::unique_ptr<MainWindow> mainWindow;
};

START_JUCE_APPLICATION (LatencyProbeApplication)
