#include <JuceHeader.h>
#include <atomic>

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

struct PluginSlot
{
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<PluginEditorWindow> editor;
    std::atomic<bool> bypassed { false };
};

class MainComponent : public juce::AudioAppComponent,
                      private juce::Timer,
                      private juce::ListBoxModel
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
        addButton.onClick = [this] { addSelected(); };
        addAndMakeVisible (addButton);
        editorButton.onClick = [this] { openEditor(); };
        addAndMakeVisible (editorButton);
        bypassButton.onClick = [this] { toggleBypass(); };
        addAndMakeVisible (bypassButton);
        upButton.onClick = [this] { moveSelected (-1); };
        addAndMakeVisible (upButton);
        downButton.onClick = [this] { moveSelected (1); };
        addAndMakeVisible (downButton);
        removeButton.onClick = [this] { removeSelected(); };
        addAndMakeVisible (removeButton);
        statusLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (statusLabel);

        chainList.setModel (this);
        chainList.setRowHeight (26);
        addAndMakeVisible (chainList);

        loadPluginCache();

        setSize (780, 840);
        setAudioChannels (2, 2);
        startTimerHz (4);
    }

    ~MainComponent() override
    {
        shutdownAudio();
        chain.clear();
    }

    void prepareToPlay (int samplesPerBlock, double sampleRate) override
    {
        currentBlockSize = samplesPerBlock;
        currentSampleRate = sampleRate;
        const juce::ScopedLock lock (chainLock);
        for (auto& slot : chain)
        {
            slot->plugin->setPlayConfigDetails (2, 2, sampleRate, samplesPerBlock);
            slot->plugin->prepareToPlay (sampleRate, samplesPerBlock);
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

        {
            const juce::ScopedTryLock tryLock (chainLock);
            if (tryLock.isLocked() && buffer.getNumChannels() >= 1)
            {
                float* channels[2] = { buffer.getWritePointer (0, bufferToFill.startSample),
                                       buffer.getNumChannels() > 1
                                           ? buffer.getWritePointer (1, bufferToFill.startSample)
                                           : buffer.getWritePointer (0, bufferToFill.startSample) };
                juce::AudioBuffer<float> view (channels, 2, bufferToFill.numSamples);
                juce::MidiBuffer midi;
                for (auto& slot : chain)
                {
                    if (slot->bypassed.load())
                        continue;
                    slot->plugin->processBlock (view, midi);
                    // mono専用プラグインは左だけ書くので、右へ複製してセンターにする
                    if (slot->plugin->getTotalNumOutputChannels() == 1)
                        view.copyFrom (1, 0, view, 0, 0, view.getNumSamples());
                }
            }
        }

        for (int out = 0; out < maxOut; ++out)
            if (activeOut[out])
                buffer.applyGain (out, bufferToFill.startSample, bufferToFill.numSamples, gain);
    }

    void releaseResources() override
    {
        const juce::ScopedLock lock (chainLock);
        for (auto& slot : chain)
            slot->plugin->releaseResources();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (12);
        infoLabel.setBounds (area.removeFromTop (54));
        gainSlider.setBounds (area.removeFromTop (32));
        auto row = area.removeFromTop (34);
        scanButton.setBounds (row.removeFromLeft (130));
        pluginBox.setBounds (row.removeFromLeft (280));
        addButton.setBounds (row.removeFromLeft (80));
        editorButton.setBounds (row.removeFromLeft (60));
        bypassButton.setBounds (row.removeFromLeft (70));
        upButton.setBounds (row.removeFromLeft (40));
        downButton.setBounds (row.removeFromLeft (40));
        removeButton.setBounds (row);
        statusLabel.setBounds (area.removeFromTop (30));
        chainList.setBounds (area.removeFromTop (140));
        selector.setBounds (area);
    }

    int getNumRows() override { return (int) chain.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (row < 0 || row >= (int) chain.size())
            return;
        if (selected)
            g.fillAll (juce::Colours::darkblue);
        g.setColour (juce::Colours::white);
        auto& slot = chain[(size_t) row];
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        const double ms = slot->plugin->getLatencySamples() * 1000.0 / sr;
        juce::String text = juce::String (row + 1) + ". " + slot->plugin->getName()
            + "  " + juce::String (ms, 2) + "ms"
            + (slot->bypassed.load() ? juce::String::fromUTF8 ("  [M バイパス中]") : juce::String());
        g.drawText (text, 8, 0, width - 16, height, juce::Justification::centredLeft);
    }

    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { openEditor(); }

private:
    juce::File cacheFile() const
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
            .getChildFile ("LatencyProbe").getChildFile ("plugins.xml");
    }

    void populatePluginBox()
    {
        pluginBox.clear();
        descriptions = knownPlugins.getTypes();
        std::sort (descriptions.begin(), descriptions.end(),
                   [] (const juce::PluginDescription& a, const juce::PluginDescription& b)
                   { return a.name.compareIgnoreCase (b.name) < 0; });
        for (int i = 0; i < descriptions.size(); ++i)
            if (! descriptions[i].isInstrument)
                pluginBox.addItem (descriptions[i].name + " (" + descriptions[i].manufacturerName + ")", i + 1);
    }

    void loadPluginCache()
    {
        auto file = cacheFile();
        if (file.existsAsFile())
        {
            if (auto xml = juce::XmlDocument::parse (file))
            {
                knownPlugins.recreateFromXml (*xml);
                populatePluginBox();
                statusLabel.setText (juce::String::fromUTF8 ("保存済み一覧を読み込み: ")
                                         + juce::String (pluginBox.getNumItems())
                                         + juce::String::fromUTF8 (" 個（再スキャンはボタンから）"),
                                     juce::dontSendNotification);
                return;
            }
        }
        statusLabel.setText (juce::String::fromUTF8 ("まず「VST3をスキャン」を押してください"),
                             juce::dontSendNotification);
    }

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
        populatePluginBox();
        auto file = cacheFile();
        file.getParentDirectory().createDirectory();
        if (auto xml = knownPlugins.createXml())
            xml->writeTo (file);
        statusLabel.setText (juce::String::fromUTF8 ("スキャン完了・保存済み: ")
                                 + juce::String (pluginBox.getNumItems())
                                 + juce::String::fromUTF8 (" 個のエフェクト"),
                             juce::dontSendNotification);
    }

    void addSelected()
    {
        const int id = pluginBox.getSelectedId();
        if (id <= 0 || id > descriptions.size())
            return;
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        const int block = currentBlockSize > 0 ? currentBlockSize : 512;
        juce::String error;
        auto instance = formatManager.createPluginInstance (descriptions[id - 1], sr, block, error);
        if (instance == nullptr)
        {
            statusLabel.setText (juce::String::fromUTF8 ("読み込み失敗: ") + error,
                                 juce::dontSendNotification);
            return;
        }
        // mono版プラグインで片側だけにならないよう、ステレオ入出力を要求する
        {
            auto layout = instance->getBusesLayout();
            if (! layout.inputBuses.isEmpty())
                layout.inputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            if (! layout.outputBuses.isEmpty())
                layout.outputBuses.getReference (0) = juce::AudioChannelSet::stereo();
            instance->setBusesLayout (layout);
        }
        instance->setPlayConfigDetails (2, 2, sr, block);
        instance->prepareToPlay (sr, block);
        auto slot = std::make_unique<PluginSlot>();
        const juce::String name = instance->getName();
        const int lat = instance->getLatencySamples();
        slot->plugin = std::move (instance);
        {
            const juce::ScopedLock lock (chainLock);
            chain.push_back (std::move (slot));
        }
        chainList.updateContent();
        chainList.selectRow ((int) chain.size() - 1);
        statusLabel.setText (name + juce::String::fromUTF8 (" を追加 / 遅延 ")
                                 + juce::String (lat * 1000.0 / sr, 2) + "ms",
                             juce::dontSendNotification);
    }

    PluginSlot* selectedSlot()
    {
        const int row = chainList.getSelectedRow();
        if (row < 0 || row >= (int) chain.size())
            return nullptr;
        return chain[(size_t) row].get();
    }

    void openEditor()
    {
        if (auto* slot = selectedSlot())
            slot->editor = std::make_unique<PluginEditorWindow> (*slot->plugin);
    }

    void toggleBypass()
    {
        if (auto* slot = selectedSlot())
        {
            slot->bypassed.store (! slot->bypassed.load());
            chainList.repaint();
        }
    }

    void moveSelected (int delta)
    {
        const int row = chainList.getSelectedRow();
        const int target = row + delta;
        if (row < 0 || target < 0 || target >= (int) chain.size())
            return;
        {
            const juce::ScopedLock lock (chainLock);
            std::swap (chain[(size_t) row], chain[(size_t) target]);
        }
        chainList.updateContent();
        chainList.selectRow (target);
    }

    void removeSelected()
    {
        const int row = chainList.getSelectedRow();
        if (row < 0 || row >= (int) chain.size())
            return;
        {
            const juce::ScopedLock lock (chainLock);
            chain.erase (chain.begin() + row);
        }
        chainList.updateContent();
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
        int plugLat = 0;
        {
            const juce::ScopedLock lock (chainLock);
            for (auto& slot : chain)
                if (! slot->bypassed.load())
                    plugLat += slot->plugin->getLatencySamples();
        }
        const double inMs  = sr > 0 ? inLat  * 1000.0 / sr : 0.0;
        const double outMs = sr > 0 ? outLat * 1000.0 / sr : 0.0;
        const double plugMs = sr > 0 ? plugLat * 1000.0 / sr : 0.0;
        infoLabel.setText (device->getTypeName() + " / " + device->getName()
                           + "  " + juce::String (sr, 0) + "Hz  buffer "
                           + juce::String (device->getCurrentBufferSizeSamples())
                           + juce::String::fromUTF8 ("\n入力遅延 ") + juce::String (inLat) + " samples ("
                           + juce::String (inMs, 2) + juce::String::fromUTF8 ("ms) / 出力遅延 ")
                           + juce::String (outLat) + " samples ("
                           + juce::String (outMs, 2) + juce::String::fromUTF8 ("ms) / プラグイン合計 ")
                           + juce::String (plugMs, 2) + juce::String::fromUTF8 ("ms / 合計 ")
                           + juce::String (inMs + outMs + plugMs, 2) + "ms",
                           juce::dontSendNotification);
        chainList.repaint();
    }

    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    juce::Array<juce::PluginDescription> descriptions;
    std::vector<std::unique_ptr<PluginSlot>> chain;
    juce::CriticalSection chainLock;
    double currentSampleRate = 0.0;
    int currentBlockSize = 0;

    juce::AudioDeviceSelectorComponent selector { deviceManager, 0, 2, 0, 2, false, false, false, false };
    juce::Slider gainSlider;
    juce::Label infoLabel;
    juce::TextButton scanButton { juce::String::fromUTF8 ("VST3をスキャン") };
    juce::ComboBox pluginBox;
    juce::TextButton addButton { juce::String::fromUTF8 ("追加") };
    juce::TextButton editorButton { juce::String::fromUTF8 ("開く") };
    juce::TextButton bypassButton { juce::String::fromUTF8 ("M切替") };
    juce::TextButton upButton { juce::String::fromUTF8 ("↑") };
    juce::TextButton downButton { juce::String::fromUTF8 ("↓") };
    juce::TextButton removeButton { juce::String::fromUTF8 ("削除") };
    juce::Label statusLabel;
    juce::ListBox chainList;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

class LatencyProbeApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "LatencyProbe"; }
    const juce::String getApplicationVersion() override { return "0.3.2"; }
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
