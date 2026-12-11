#pragma once

#include <memory>
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "StemForgeView.h"
#include "StemPeaks.h"

// Connects the view to the processor, and owns the file choosers and messages.
class StemForgeAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            private juce::Timer,
                                            private juce::ChangeListener
{
public:
    explicit StemForgeAudioProcessorEditor (StemForgeAudioProcessor&);
    ~StemForgeAudioProcessorEditor() override;

    void resized() override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshFromProcessor();
    void refreshPeaks (bool separating);
    void chooseSourceFile();
    void chooseExportDirectory();
    void confirmDeleteCache();

    StemForgeAudioProcessor& processor;
    juce::SharedResourcePointer<stemforge::StemForgeLookAndFeel> lookAndFeel;
    stemforge::StemForgeView view;
    stemforge::StemPeakLoader peakLoader;
    juce::String loadedPeaks;
    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemForgeAudioProcessorEditor)
};
