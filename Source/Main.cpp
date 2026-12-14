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

enum class SlotKind { vst, gain, gate, eq, comp, limiter };
struct PluginSlot
{
    SlotKind kind = SlotKind::vst;
    juce::String builtinName;
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    std::unique_ptr<PluginEditorWindow> editor;
    std::unique_ptr<juce::DocumentWindow> builtinEditor;
    std::atomic<bool> bypassed { false };
    // 標準FXパラメータ (kindごとに意味が変わる)
    std::array<std::atomic<float>, 12> params {};
    float env = 0.0f;
    struct BQState { float x1=0,x2=0,y1=0,y2=0; };
    std::array<std::array<BQState, 10>, 2> bqState {};
    juce::String displayName() const
    { return kind == SlotKind::vst && plugin != nullptr ? plugin->getName() : builtinName; }
    int latencySamples() const
    { return kind == SlotKind::vst && plugin != nullptr ? plugin->getLatencySamples() : 0; }
};


class SpectrumComponent : public juce::Component, private juce::Timer
{
public:
    SpectrumComponent() { startTimerHz (30); }
    void pushSamples (const float* data, int num)
    {
        for (int i = 0; i < num; ++i)
        {
            fifo[(size_t) fifoIndex++] = data[i];
            if (fifoIndex >= fftSize) { fifoIndex = 0; ready.store (true); }
        }
    }
    void paint (juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.fillAll (juce::Colour (0xff101826));
        const float labelW = 34.0f;
        auto plot = bounds.withTrimmedLeft (labelW).withTrimmedBottom (16.0f);
        auto yFor = [&] (float db) { return plot.getY() + (5.0f - db) / 65.0f * plot.getHeight(); };
        const struct { float db; juce::Colour c; } lines[] = {
            { 5.0f, juce::Colours::grey }, { 0.0f, juce::Colours::red },
            { -10.0f, juce::Colours::yellow }, { -20.0f, juce::Colours::darkgrey },
            { -40.0f, juce::Colours::darkgrey }, { -60.0f, juce::Colours::darkgrey } };
        g.setFont (11.0f);
        for (auto& l : lines)
        {
            g.setColour (l.c.withAlpha (0.7f));
            g.drawHorizontalLine ((int) yFor (l.db), plot.getX(), plot.getRight());
            g.setColour (juce::Colours::lightgrey);
            g.drawText (juce::String ((int) l.db), 0, (int) yFor (l.db) - 7, (int) labelW - 4, 14,
                        juce::Justification::centredRight);
        }
        g.setColour (juce::Colours::lightgrey);
        const struct { double f; const char* t; } freqs[] = {
            {20,"20"},{100,"100"},{1000,"1k"},{10000,"10k"},{20000,"20kHz"} };
        for (auto& fr : freqs)
        {
            const float x = plot.getX() + (float) (std::log10 (fr.f / 20.0) / 3.0) * plot.getWidth();
            g.drawText (fr.t, (int) x - 20, (int) plot.getBottom() + 2, 40, 12,
                        juce::Justification::centred);
        }
        const int bands = 31;
        const float bw = plot.getWidth() / bands;
        for (int b = 0; b < bands; ++b)
        {
            const float db = bandDb[(size_t) b];
            const float x = plot.getX() + b * bw;
            g.setColour (db > 0.0f ? juce::Colours::red : juce::Colour (0xff35c4e8));
            g.fillRect (x + 1.0f, yFor (juce::jmax (db, -60.0f)), bw - 2.0f,
                        yFor (-60.0f) - yFor (juce::jmax (db, -60.0f)));
            g.setColour (juce::Colours::white);
            g.fillRect (x + 1.0f, yFor (peakDb[(size_t) b]) - 1.0f, bw - 2.0f, 2.0f);
        }
    }
private:

    void timerCallback() override
    {
        if (ready.exchange (false))
        {
            std::copy (fifo.begin(), fifo.end(), fftData.begin());
            window.multiplyWithWindowingTable (fftData.data(), fftSize);
            fft.performFrequencyOnlyForwardTransform (fftData.data());
            const double sr = sampleRate.load();
            for (int b = 0; b < 31; ++b)
            {
                const double f0 = 20.0 * std::pow (1000.0, b / 31.0);
                const double f1 = 20.0 * std::pow (1000.0, (b + 1) / 31.0);
                int i0 = juce::jmax (1, (int) (f0 * fftSize / sr));
                int i1 = juce::jmax (i0 + 1, (int) (f1 * fftSize / sr));
                float mag = 0.0f;
                for (int i = i0; i < juce::jmin (i1, fftSize / 2); ++i)
                    mag = juce::jmax (mag, fftData[(size_t) i]);
                const float db = juce::Decibels::gainToDecibels (mag / (fftSize * 0.25f), -60.0f);
                bandDb[(size_t) b] = juce::jlimit (-60.0f, 5.0f, db);
                if (bandDb[(size_t) b] >= peakDb[(size_t) b])
                { peakDb[(size_t) b] = bandDb[(size_t) b]; peakHold[(size_t) b] = 60; }
            }
        }
        for (int b = 0; b < 31; ++b)
        {
            if (peakHold[(size_t) b] > 0) --peakHold[(size_t) b];
            else peakDb[(size_t) b] = juce::jmax (bandDb[(size_t) b], peakDb[(size_t) b] - 10.0f / 30.0f);
        }
        repaint();
    }
public:
    std::atomic<double> sampleRate { 48000.0 };
private:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize = 1 << fftOrder;
    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> window { fftSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, fftSize> fifo {};
    std::array<float, fftSize * 2> fftData {};
    int fifoIndex = 0;
    std::atomic<bool> ready { false };
    std::array<float, 31> bandDb {};
    std::array<float, 31> peakDb {};
    std::array<int, 31> peakHold {};
};

struct BiquadCoeffs { float b0=1,b1=0,b2=0,a1=0,a2=0; };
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
        categoryBox.addItem (juce::String::fromUTF8 ("すべて"), 1);
        categoryBox.addItem (juce::String::fromUTF8 ("ゲイン・EQ類"), 2);
        categoryBox.addItem (juce::String::fromUTF8 ("ダイナミクス"), 3);
        categoryBox.addItem (juce::String::fromUTF8 ("空間系"), 4);
        categoryBox.addItem (juce::String::fromUTF8 ("その他"), 5);
        categoryBox.addItem (juce::String::fromUTF8 ("標準プラグイン"), 6);
        categoryBox.setSelectedId (1, juce::dontSendNotification);
        categoryBox.onChange = [this] { populatePluginBox(); };
        addAndMakeVisible (categoryBox);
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

        addAndMakeVisible (spectrum);
        auto setupSlider = [this] (juce::Slider& sl, juce::Label& lb, const char* name,
                                   double lo, double hi, double def, const char* suffix)
        {
            sl.setRange (lo, hi, 0.1); sl.setValue (def);
            sl.setTextValueSuffix (suffix);
            lb.setText (juce::String::fromUTF8 (name), juce::dontSendNotification);
            addAndMakeVisible (sl); addAndMakeVisible (lb);
        };
        setupSlider (inGainSlider, inGainLabel, "入力ゲイン", -12, 24, 0, " dB");
        setupSlider (gateSlider, gateLabel, "ゲート", -60, 0, -50, " dB");
        setupSlider (compSlider, compLabel, "コンプ閾値", -40, 0, -18, " dB");
        setupSlider (ratioSlider, ratioLabel, "比率", 1, 10, 3, " :1");
        setupSlider (limiterSlider, limiterLabel, "リミッター", -12, 0, -1, " dB");
        setupSlider (lcSlider, lcLabel, "ローカット", 20, 300, 80, " Hz");
        setupSlider (hcSlider, hcLabel, "ハイカット", 4000, 20000, 16000, " Hz");
        const char* eqNames[8] = { "62", "125", "250", "500", "1k", "2k", "4k", "8k" };
        for (int i = 0; i < 8; ++i)
            setupSlider (eqSliders[(size_t) i], eqLabels[(size_t) i], eqNames[i], -15, 15, 0, " dB");
        fxButton.onClick = [this] { openFxWindow(); };
        addAndMakeVisible (fxButton);
        chainList.setModel (this);
        chainList.setRowHeight (38);
        addAndMakeVisible (chainList);

        loadPluginCache();

        setSize (820, 1020);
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
        spectrum.sampleRate.store (sampleRate);
        for (auto& ch : biquadState) for (auto& st : ch) st = {};
        const juce::ScopedLock lock (chainLock);
        for (auto& slot : chain)
            if (slot->plugin != nullptr)
            {
                slot->plugin->setPlayConfigDetails (2, 2, sampleRate, samplesPerBlock);
                slot->plugin->prepareToPlay (sampleRate, samplesPerBlock);
            }
    }


    void processBuiltin (PluginSlot& slot, juce::AudioBuffer<float>& view)
    {
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        const int num = view.getNumSamples();
        auto p = [&slot] (int i) { return slot.params[(size_t) i].load(); };
        if (slot.kind == SlotKind::gain)
        {
            view.applyGain (juce::Decibels::decibelsToGain (p (0)));
            return;
        }
        if (slot.kind == SlotKind::eq)
        {
            // params[0]=ローカットHz, [1..8]=62..8kゲイン, [9]=ハイカットHz
            std::array<BiquadCoeffs, 10> cf;
            auto make = [sr] (double freq, double gainDb, double q, int type)
            {
                const double w = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, freq) / sr;
                const double alpha = std::sin (w) / (2.0 * q);
                const double cw = std::cos (w);
                const double A = std::pow (10.0, gainDb / 40.0);
                double b0,b1,b2,a0,a1,a2;
                if (type == 1)      { b0=(1+cw)/2; b1=-(1+cw); b2=(1+cw)/2; a0=1+alpha; a1=-2*cw; a2=1-alpha; }
                else if (type == 2) { b0=(1-cw)/2; b1=(1-cw);  b2=(1-cw)/2; a0=1+alpha; a1=-2*cw; a2=1-alpha; }
                else { b0=1+alpha*A; b1=-2*cw; b2=1-alpha*A; a0=1+alpha/A; a1=-2*cw; a2=1-alpha/A; }
                return BiquadCoeffs { (float)(b0/a0), (float)(b1/a0), (float)(b2/a0), (float)(a1/a0), (float)(a2/a0) };
            };
            cf[0] = make (p (0), 0, 0.707, 1);
            const double freqs[8] = { 62,125,250,500,1000,2000,4000,8000 };
            for (int i = 0; i < 8; ++i) cf[(size_t) i + 1] = make (freqs[i], p (i + 1), 1.0, 0);
            cf[9] = make (p (9), 0, 0.707, 2);
            for (int ch = 0; ch < 2; ++ch)
            {
                auto* d = view.getWritePointer (ch);
                for (int i = 0; i < num; ++i)
                {
                    float y = d[i];
                    for (int b = 0; b < 10; ++b)
                    {
                        auto& st = slot.bqState[(size_t) ch][(size_t) b];
                        const float out = cf[(size_t) b].b0 * y + cf[(size_t) b].b1 * st.x1
                            + cf[(size_t) b].b2 * st.x2 - cf[(size_t) b].a1 * st.y1 - cf[(size_t) b].a2 * st.y2;
                        st.x2 = st.x1; st.x1 = y; st.y2 = st.y1; st.y1 = out; y = out;
                    }
                    d[i] = y;
                }
            }
            return;
        }
        // gate / comp / limiter (linked)
        const float attack = std::exp (-1.0f / (0.005f * (float) sr));
        const float release = std::exp (-1.0f / (0.150f * (float) sr));
        for (int i = 0; i < num; ++i)
        {
            float x[2] = { view.getSample (0, i), view.getSample (1, i) };
            const float level = juce::jmax (std::abs (x[0]), std::abs (x[1]));
            slot.env = level > slot.env ? attack * slot.env + (1.0f - attack) * level
                                        : release * slot.env + (1.0f - release) * level;
            float g = 1.0f;
            if (slot.kind == SlotKind::gate)
            {
                const float th = juce::Decibels::decibelsToGain (p (0));
                g = slot.env >= th ? 1.0f : slot.env / juce::jmax (th, 1.0e-6f) * 0.1f;
            }
            else if (slot.kind == SlotKind::comp)
            {
                const float th = juce::Decibels::decibelsToGain (p (0));
                const float ratio = juce::jmax (1.0f, p (1));
                if (slot.env > th) g = std::pow (th / slot.env, 1.0f - 1.0f / ratio);
            }
            for (int ch = 0; ch < 2; ++ch)
            {
                float y = x[ch] * g;
                if (slot.kind == SlotKind::limiter)
                {
                    const float ceil = juce::Decibels::decibelsToGain (p (0));
                    y = juce::jlimit (-ceil, ceil, y);
                }
                view.setSample (ch, i, y);
            }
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
                    if (slot->kind == SlotKind::vst)
                    {
                        slot->plugin->processBlock (view, midi);
                        if (slot->plugin->getTotalNumOutputChannels() == 1)
                            view.copyFrom (1, 0, view, 0, 0, view.getNumSamples());
                    }
                    else
                        processBuiltin (*slot, view);
                }
            }
        }


        if (buffer.getNumChannels() > 0)
            spectrum.pushSamples (buffer.getReadPointer (0, bufferToFill.startSample),
                                  bufferToFill.numSamples);
        for (int out = 0; out < maxOut; ++out)
            if (activeOut[out])
                buffer.applyGain (out, bufferToFill.startSample, bufferToFill.numSamples, gain);
    }

    void releaseResources() override
    {
        const juce::ScopedLock lock (chainLock);
        for (auto& slot : chain)
            if (slot->plugin != nullptr)
                slot->plugin->releaseResources();
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced (12);
        infoLabel.setBounds (area.removeFromTop (54));
        gainSlider.setBounds (area.removeFromTop (32));
        auto row = area.removeFromTop (34);
        scanButton.setBounds (row.removeFromLeft (120));
        categoryBox.setBounds (row.removeFromLeft (120));
        pluginBox.setBounds (row.removeFromLeft (220));
        addButton.setBounds (row.removeFromLeft (80));
        editorButton.setBounds (row.removeFromLeft (60));
        bypassButton.setBounds (row.removeFromLeft (70));
        upButton.setBounds (row.removeFromLeft (40));
        downButton.setBounds (row.removeFromLeft (40));
        removeButton.setBounds (row);
        statusLabel.setBounds (area.removeFromTop (30));
        spectrum.setBounds (area.removeFromTop (186));
        {
            auto r = area.removeFromTop (30);
            inGainLabel.setBounds (r.removeFromLeft (110));
            inGainSlider.setBounds (r);
        }
        chainList.setBounds (area.removeFromTop (140));
        selector.setBounds (area);
    }

    int getNumRows() override { return (int) chain.size(); }

    void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (row < 0 || row >= (int) chain.size())
            return;
        auto& slot = chain[(size_t) row];
        g.fillAll (selected ? juce::Colour (0xff2a4a7a) : juce::Colour (0xff1c2735));
        g.setColour (juce::Colour (0xff35c4e8));
        g.fillRect (0, 0, 4, height);
        g.setColour (juce::Colours::white);
        g.setFont (15.0f);
        const double sr = currentSampleRate > 0 ? currentSampleRate : 48000.0;
        const double ms = slot->latencySamples() * 1000.0 / sr;
        g.drawText (juce::String (row + 1) + ". " + slot->displayName()
                        + "   " + juce::String (ms, 2) + "ms",
                    14, 0, width - 90, height, juce::Justification::centredLeft);
        // Mボタン (右端)
        auto mRect = juce::Rectangle<int> (width - 52, 6, 40, height - 12);
        g.setColour (slot->bypassed.load() ? juce::Colours::red : juce::Colour (0xff33465e));
        g.fillRoundedRectangle (mRect.toFloat(), 6.0f);
        g.setColour (juce::Colours::white);
        g.drawText ("M", mRect, juce::Justification::centred);
    }

    void listBoxItemClicked (int row, const juce::MouseEvent& e) override
    {
        if (row < 0 || row >= (int) chain.size())
            return;
        if (e.x >= chainList.getWidth() - 60)
        {
            auto& slot = chain[(size_t) row];
            slot->bypassed.store (! slot->bypassed.load());
            chainList.repaint();
        }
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
        const int cat = categoryBox.getSelectedId();
        auto matches = [cat] (const juce::PluginDescription& d)
        {
            const auto c = d.category.toLowerCase();
            const auto n = d.name.toLowerCase();
            auto has = [&] (std::initializer_list<const char*> words)
            {
                for (auto* w : words) if (c.contains (w) || n.contains (w)) return true;
                return false;
            };
            switch (cat)
            {
                case 2: return has ({ "eq", "equali", "filter", "gain", "volume", "channel strip" });
                case 3: return has ({ "dynamics", "compress", "limiter", "gate", "expander", "de-ess", "leveler" });
                case 4: return has ({ "reverb", "delay", "echo", "chorus", "phaser", "flanger", "modulation", "spatial" });
                case 5: return ! has ({ "eq", "equali", "filter", "gain", "volume", "channel strip",
                                         "dynamics", "compress", "limiter", "gate", "expander", "de-ess", "leveler",
                                         "reverb", "delay", "echo", "chorus", "phaser", "flanger", "modulation", "spatial" });
                default: return true;
            }
        };
        if (cat == 1 || cat == 6)
        {
            const char* names[5] = { "標準: ゲイン", "標準: ゲート", "標準: EQ", "標準: コンプ", "標準: リミッター" };
            for (int i = 0; i < 5; ++i)
                pluginBox.addItem (juce::String::fromUTF8 (names[i]), 10001 + i);
        }
        if (cat != 6)
            for (int i = 0; i < descriptions.size(); ++i)
                if (! descriptions[i].isInstrument && matches (descriptions[i]))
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
        if (id >= 10001 && id <= 10005)
        {
            auto slot = std::make_unique<PluginSlot>();
            const SlotKind kinds[5] = { SlotKind::gain, SlotKind::gate, SlotKind::eq, SlotKind::comp, SlotKind::limiter };
            const char* names[5] = { "標準: ゲイン", "標準: ゲート", "標準: EQ", "標準: コンプ", "標準: リミッター" };
            slot->kind = kinds[id - 10001];
            slot->builtinName = juce::String::fromUTF8 (names[id - 10001]);
            for (auto& prm : slot->params) prm.store (0.0f);
            if (slot->kind == SlotKind::gate) slot->params[0].store (-50.0f);
            if (slot->kind == SlotKind::comp) { slot->params[0].store (-18.0f); slot->params[1].store (3.0f); }
            if (slot->kind == SlotKind::limiter) slot->params[0].store (-1.0f);
            if (slot->kind == SlotKind::eq) { slot->params[0].store (80.0f); slot->params[9].store (16000.0f); }
            {
                const juce::ScopedLock lock (chainLock);
                chain.push_back (std::move (slot));
            }
            chainList.updateContent();
            chainList.selectRow ((int) chain.size() - 1);
            statusLabel.setText (juce::String::fromUTF8 (names[id - 10001])
                                     + juce::String::fromUTF8 (" を追加（開くで調整）"),
                                 juce::dontSendNotification);
            return;
        }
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
        auto* slot = selectedSlot();
        if (slot == nullptr) return;
        if (slot->kind == SlotKind::vst)
        {
            slot->editor = std::make_unique<PluginEditorWindow> (*slot->plugin);
            return;
        }
        struct Content : public juce::Component
        {
            PluginSlot& slot;
            std::vector<std::unique_ptr<juce::Slider>> sliders;
            std::vector<std::unique_ptr<juce::Label>> labels;
            explicit Content (PluginSlot& sl) : slot (sl)
            {
                auto add = [this] (int idx, const char* name, double lo, double hi, const char* suffix)
                {
                    auto lb = std::make_unique<juce::Label>();
                    lb->setText (juce::String::fromUTF8 (name), juce::dontSendNotification);
                    addAndMakeVisible (*lb); labels.push_back (std::move (lb));
                    auto sld = std::make_unique<juce::Slider>();
                    sld->setRange (lo, hi, 0.1);
                    sld->setValue (slot.params[(size_t) idx].load(), juce::dontSendNotification);
                    sld->setTextValueSuffix (suffix);
                    sld->onValueChange = [this, idx, s = sld.get()]
                    { slot.params[(size_t) idx].store ((float) s->getValue()); };
                    addAndMakeVisible (*sld); sliders.push_back (std::move (sld));
                };
                switch (slot.kind)
                {
                    case SlotKind::gain: add (0, "ゲイン", -24, 24, " dB"); break;
                    case SlotKind::gate: add (0, "閾値", -60, 0, " dB"); break;
                    case SlotKind::comp: add (0, "閾値", -40, 0, " dB"); add (1, "比率", 1, 10, " :1"); break;
                    case SlotKind::limiter: add (0, "上限", -12, 0, " dB"); break;
                    case SlotKind::eq:
                    {
                        add (0, "ローカット", 20, 300, " Hz");
                        const char* n[8] = { "62","125","250","500","1k","2k","4k","8k" };
                        for (int i = 0; i < 8; ++i) add (i + 1, n[i], -15, 15, " dB");
                        add (9, "ハイカット", 4000, 20000, " Hz");
                        break;
                    }
                    default: break;
                }
                setSize (520, 60 + (int) sliders.size() * 34);
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (12);
                for (size_t i = 0; i < sliders.size(); ++i)
                {
                    auto r = area.removeFromTop (32);
                    labels[i]->setBounds (r.removeFromLeft (110));
                    sliders[i]->setBounds (r);
                }
            }
        };
        struct Win : public juce::DocumentWindow
        {
            explicit Win (PluginSlot& sl)
                : DocumentWindow (sl.displayName(), juce::Colours::darkgrey, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new Content (sl), true);
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        slot->builtinEditor = std::make_unique<Win> (*slot);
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

    void openFxWindow()
    {
        struct FxContent : public juce::Component
        {
            MainComponent& owner;
            explicit FxContent (MainComponent& o) : owner (o)
            {
                for (auto* c : std::initializer_list<juce::Component*> {
                        &owner.gateLabel, &owner.gateSlider, &owner.compLabel, &owner.compSlider,
                        &owner.ratioLabel, &owner.ratioSlider, &owner.limiterLabel, &owner.limiterSlider,
                        &owner.lcLabel, &owner.lcSlider, &owner.hcLabel, &owner.hcSlider })
                    addAndMakeVisible (c);
                for (int i = 0; i < 8; ++i)
                {
                    owner.eqSliders[(size_t) i].setSliderStyle (juce::Slider::LinearVertical);
                    owner.eqSliders[(size_t) i].setTextBoxStyle (juce::Slider::TextBoxBelow, false, 56, 20);
                    addAndMakeVisible (owner.eqLabels[(size_t) i]);
                    addAndMakeVisible (owner.eqSliders[(size_t) i]);
                }
                setSize (640, 520);
            }
            void resized() override
            {
                auto area = getLocalBounds().reduced (12);
                auto row = [&area] (juce::Label& lb, juce::Slider& sl)
                {
                    auto r = area.removeFromTop (28);
                    lb.setBounds (r.removeFromLeft (110)); sl.setBounds (r);
                };
                row (owner.gateLabel, owner.gateSlider);
                row (owner.compLabel, owner.compSlider);
                row (owner.ratioLabel, owner.ratioSlider);
                row (owner.limiterLabel, owner.limiterSlider);
                row (owner.lcLabel, owner.lcSlider);
                row (owner.hcLabel, owner.hcSlider);
                area.removeFromTop (10);
                const int w = area.getWidth() / 8;
                for (int i = 0; i < 8; ++i)
                {
                    auto cell = area.removeFromLeft (w);
                    owner.eqLabels[(size_t) i].setBounds (cell.removeFromTop (20));
                    owner.eqSliders[(size_t) i].setBounds (cell);
                }
            }
        };
        struct FxWindow : public juce::DocumentWindow
        {
            explicit FxWindow (MainComponent& o)
                : DocumentWindow (juce::String::fromUTF8 ("FX+ 標準FX"),
                                  juce::Colours::darkgrey, DocumentWindow::closeButton)
            {
                setUsingNativeTitleBar (true);
                setContentOwned (new FxContent (o), true);
                centreWithSize (getWidth(), getHeight());
                setVisible (true);
            }
            void closeButtonPressed() override { setVisible (false); }
        };
        fxWindow = std::make_unique<FxWindow> (*this);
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
                    plugLat += slot->latencySamples();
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


    struct Biquad { float b0=1,b1=0,b2=0,a1=0,a2=0; };
    struct BiquadState { float x1=0,x2=0,y1=0,y2=0; };
    static float processBiquad (const Biquad& c, BiquadState& st, float x)
    {
        const float y = c.b0 * x + c.b1 * st.x1 + c.b2 * st.x2 - c.a1 * st.y1 - c.a2 * st.y2;
        st.x2 = st.x1; st.x1 = x; st.y2 = st.y1; st.y1 = y;
        return y;
    }
    void updateCoeffs (double sr)
    {
        auto make = [sr] (double freq, double gainDb, double q, int type) // 0=peak 1=lowcut 2=highcut
        {
            const double w = 2.0 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, freq) / sr;
            const double alpha = std::sin (w) / (2.0 * q);
            const double cw = std::cos (w);
            const double A = std::pow (10.0, gainDb / 40.0);
            double b0,b1,b2,a0,a1,a2;
            if (type == 1)      { b0=(1+cw)/2; b1=-(1+cw); b2=(1+cw)/2; a0=1+alpha; a1=-2*cw; a2=1-alpha; }
            else if (type == 2) { b0=(1-cw)/2; b1=(1-cw);  b2=(1-cw)/2; a0=1+alpha; a1=-2*cw; a2=1-alpha; }
            else { b0=1+alpha*A; b1=-2*cw; b2=1-alpha*A; a0=1+alpha/A; a1=-2*cw; a2=1-alpha/A; }
            return Biquad { (float)(b0/a0), (float)(b1/a0), (float)(b2/a0), (float)(a1/a0), (float)(a2/a0) };
        };
        coeffs[0] = make (lcSlider.getValue(), 0, 0.707, 1);
        const double freqs[8] = { 62,125,250,500,1000,2000,4000,8000 };
        for (int i = 0; i < 8; ++i)
            coeffs[(size_t) i + 1] = make (freqs[i], eqSliders[(size_t) i].getValue(), 1.0, 0);
        coeffs[9] = make (hcSlider.getValue(), 0, 0.707, 2);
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
    juce::ComboBox categoryBox;
    juce::TextButton addButton { juce::String::fromUTF8 ("追加") };
    juce::TextButton editorButton { juce::String::fromUTF8 ("開く") };
    juce::TextButton bypassButton { juce::String::fromUTF8 ("M切替") };
    juce::TextButton upButton { juce::String::fromUTF8 ("↑") };
    juce::TextButton downButton { juce::String::fromUTF8 ("↓") };
    juce::TextButton removeButton { juce::String::fromUTF8 ("削除") };
    juce::Label statusLabel;
    SpectrumComponent spectrum;
    juce::TextButton fxButton { "FX+" };
    std::unique_ptr<juce::DocumentWindow> fxWindow;
    juce::Slider inGainSlider, gateSlider, compSlider, ratioSlider, limiterSlider, lcSlider, hcSlider;
    juce::Label inGainLabel, gateLabel, compLabel, ratioLabel, limiterLabel, lcLabel, hcLabel;
    std::array<juce::Slider, 8> eqSliders;
    std::array<juce::Label, 8> eqLabels;
    std::array<Biquad, 10> coeffs;
    std::array<std::array<BiquadState, 10>, 2> biquadState;
    float env = 0.0f, compEnv = 0.0f;
    juce::ListBox chainList;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

class LatencyProbeApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "LatencyProbe"; }
    const juce::String getApplicationVersion() override { return "0.5.0"; }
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
