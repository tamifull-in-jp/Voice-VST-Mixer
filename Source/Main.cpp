#include <JuceHeader.h>

class MainComponent : public juce::AudioAppComponent,
                      private juce::Timer
{
public:
    MainComponent()
    {
        addAndMakeVisible (selector);
        gainSlider.setRange (0.0, 1.5, 0.01);
        gainSlider.setValue (0.8);
        gainSlider.setTextValueSuffix (" gain");
        addAndMakeVisible (gainSlider);
        infoLabel.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (infoLabel);
        setSize (720, 560);
        setAudioChannels (2, 2);
        startTimerHz (4);
    }

    ~MainComponent() override { shutdownAudio(); }

    void prepareToPlay (int, double) override {}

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

        for (int out = 0; out < maxOut; ++out)
        {
            if (! activeOut[out])
            {
                bufferToFill.buffer->clear (out, bufferToFill.startSample, bufferToFill.numSamples);
                continue;
            }
            const int in = juce::jmin (out, juce::jmax (0, maxIn - 1));
            if (activeIn[in])
            {
                if (in != out)
                    bufferToFill.buffer->copyFrom (out, bufferToFill.startSample,
                                                   *bufferToFill.buffer, in,
                                                   bufferToFill.startSample, bufferToFill.numSamples);
                bufferToFill.buffer->applyGain (out, bufferToFill.startSample,
                                                bufferToFill.numSamples, gain);
            }
            else
            {
                bufferToFill.buffer->clear (out, bufferToFill.startSample, bufferToFill.numSamples);
            }
        }
    }

    void releaseResources() override {}

    void resized() override
    {
        auto area = getLocalBounds().reduced (12);
        infoLabel.setBounds (area.removeFromTop (54));
        gainSlider.setBounds (area.removeFromTop (32));
        selector.setBounds (area);
    }

private:
    void timerCallback() override
    {
        auto* device = deviceManager.getCurrentAudioDevice();
        if (device == nullptr)
        {
            infoLabel.setText ("デバイス未選択", juce::dontSendNotification);
            return;
        }
        const double sr = device->getCurrentSampleRate();
        const int inLat  = device->getInputLatencyInSamples();
        const int outLat = device->getOutputLatencyInSamples();
        const double inMs  = sr > 0 ? inLat  * 1000.0 / sr : 0.0;
        const double outMs = sr > 0 ? outLat * 1000.0 / sr : 0.0;
        infoLabel.setText (device->getTypeName() + " / " + device->getName()
                           + "  " + juce::String (sr, 0) + "Hz  buffer "
                           + juce::String (device->getCurrentBufferSizeSamples())
                           + "\n入力遅延 " + juce::String (inLat) + " samples ("
                           + juce::String (inMs, 2) + "ms) / 出力遅延 "
                           + juce::String (outLat) + " samples ("
                           + juce::String (outMs, 2) + "ms) / 合計 "
                           + juce::String (inMs + outMs, 2) + "ms",
                           juce::dontSendNotification);
    }

    juce::AudioDeviceSelectorComponent selector { deviceManager, 0, 2, 0, 2, false, false, false, false };
    juce::Slider gainSlider;
    juce::Label infoLabel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
};

class LatencyProbeApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "LatencyProbe"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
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
