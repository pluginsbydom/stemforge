#pragma once

#include <array>
#include <memory>
#include <JuceHeader.h>
#include "PluginProcessor.h"

class StemForgeAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            public juce::FileDragAndDropTarget,
                                            private juce::Timer,
                                            private juce::ChangeListener
{
public:
    explicit StemForgeAudioProcessorEditor (StemForgeAudioProcessor&);
    ~StemForgeAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override;
    void fileDragExit (const juce::StringArray&) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void refreshFromProcessor();
    void chooseSourceFile();
    void chooseExportDirectory();
    void updateMix (std::size_t index);
    static bool isSupportedAudioFile (const juce::File& file);
    static juce::String formatTime (double seconds);

    StemForgeAudioProcessor& processor;
    juce::Label titleLabel;
    juce::Label sourceLabel;
    juce::Label statusLabel;
    juce::Label timeLabel;
    juce::TextButton browseButton { "Choose file" };
    juce::TextButton playButton { "Play" };
    juce::TextButton stopButton { "Stop" };
    juce::TextButton exportButton { "Export WAVs" };
    juce::TextButton reprocessButton { "Reprocess" };
    juce::TextButton cancelButton { "Cancel" };
    juce::TextButton deleteCacheButton { "Delete cache" };
    juce::Slider positionSlider;
    std::array<juce::Label, stemforge::stemCount> stemLabels;
    std::array<juce::Slider, stemforge::stemCount> gainSliders;
    std::array<juce::ToggleButton, stemforge::stemCount> muteButtons;
    std::array<juce::ToggleButton, stemforge::stemCount> soloButtons;
    double displayedProgress = 0.0;
    juce::ProgressBar progressBar { displayedProgress };
    std::unique_ptr<juce::FileChooser> fileChooser;
    bool dragActive = false;
    juce::Rectangle<int> mixerPanel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemForgeAudioProcessorEditor)
};
