#include "PluginEditor.h"

namespace
{
const auto background = juce::Colour (0xff11131a);
const auto panel = juce::Colour (0xff1d2230);
const auto accent = juce::Colour (0xff65e6b4);
const auto secondary = juce::Colour (0xff7c8ca8);
}

StemForgeAudioProcessorEditor::StemForgeAudioProcessorEditor (StemForgeAudioProcessor& owner)
    : AudioProcessorEditor (&owner), processor (owner)
{
    setSize (760, 600);
    setResizable (true, true);
    setResizeLimits (680, 540, 1100, 820);

    titleLabel.setText ("STEMFORGE", juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    titleLabel.setColour (juce::Label::textColourId, accent);
    addAndMakeVisible (titleLabel);

    sourceLabel.setText ("Drop a song here", juce::dontSendNotification);
    sourceLabel.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    sourceLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (sourceLabel);

    statusLabel.setJustificationType (juce::Justification::centred);
    statusLabel.setColour (juce::Label::textColourId, secondary);
    addAndMakeVisible (statusLabel);

    timeLabel.setJustificationType (juce::Justification::centredRight);
    timeLabel.setColour (juce::Label::textColourId, secondary);
    addAndMakeVisible (timeLabel);

    addAndMakeVisible (progressBar);
    progressBar.setColour (juce::ProgressBar::foregroundColourId, accent);
    progressBar.setColour (juce::ProgressBar::backgroundColourId, panel);

    positionSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    positionSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    positionSlider.setRange (0.0, 1.0, 0.001);
    positionSlider.onValueChange = [this]
    {
        if (positionSlider.isMouseButtonDown())
            processor.setPreviewPosition (positionSlider.getValue());
    };
    addAndMakeVisible (positionSlider);

    const auto configureButton = [this] (juce::TextButton& button)
    {
        button.setColour (juce::TextButton::buttonColourId, panel.brighter (0.08f));
        button.setColour (juce::TextButton::buttonOnColourId, accent.darker (0.35f));
        addAndMakeVisible (button);
    };
    configureButton (browseButton);
    configureButton (playButton);
    configureButton (stopButton);
    configureButton (exportButton);
    configureButton (reprocessButton);
    configureButton (cancelButton);
    configureButton (deleteCacheButton);

    browseButton.onClick = [this] { chooseSourceFile(); };
    playButton.onClick = [this] { processor.playPreview(); };
    stopButton.onClick = [this] { processor.stopPreview(); };
    exportButton.onClick = [this] { chooseExportDirectory(); };
    reprocessButton.onClick = [this]
    {
        const auto source = processor.getSourceFile();
        if (source.existsAsFile())
            processor.startSeparation (source, true);
    };
    cancelButton.onClick = [this] { processor.cancelSeparation(); };
    deleteCacheButton.onClick = [this]
    {
        juce::AlertWindow::showOkCancelBox (
            juce::MessageBoxIconType::WarningIcon,
            "Delete cached stems?",
            "This removes only the cached stems for the current song. The source audio is not changed.",
            "Delete", "Keep", this,
            juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer<StemForgeAudioProcessorEditor> (this)] (int result)
            {
                if (safe == nullptr || result == 0)
                    return;
                juce::String error;
                if (! safe->processor.deleteCurrentCache (error))
                    juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Cache", error);
            }));
    };

    for (std::size_t index = 0; index < stemforge::stemCount; ++index)
    {
        stemLabels[index].setText (stemforge::displayName (index), juce::dontSendNotification);
        stemLabels[index].setFont (juce::FontOptions (15.0f, juce::Font::bold));
        addAndMakeVisible (stemLabels[index]);

        auto& slider = gainSliders[index];
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 22);
        slider.setRange (-60.0, 6.0, 0.1);
        slider.setTextValueSuffix (" dB");
        slider.onValueChange = [this, index] { updateMix (index); };
        addAndMakeVisible (slider);

        muteButtons[index].setButtonText ("M");
        soloButtons[index].setButtonText ("S");
        muteButtons[index].onClick = [this, index] { updateMix (index); };
        soloButtons[index].onClick = [this, index] { updateMix (index); };
        addAndMakeVisible (muteButtons[index]);
        addAndMakeVisible (soloButtons[index]);

        const auto mix = processor.getStemMixState (index);
        slider.setValue (juce::Decibels::gainToDecibels (mix.gain, -60.0f), juce::dontSendNotification);
        muteButtons[index].setToggleState (mix.muted, juce::dontSendNotification);
        soloButtons[index].setToggleState (mix.solo, juce::dontSendNotification);
    }

    processor.addChangeListener (this);
    refreshFromProcessor();
    startTimerHz (15);
}

StemForgeAudioProcessorEditor::~StemForgeAudioProcessorEditor()
{
    processor.removeChangeListener (this);
}

void StemForgeAudioProcessorEditor::paint (juce::Graphics& graphics)
{
    juce::ColourGradient gradient (background.brighter (0.04f), 0.0f, 0.0f,
                                   background.darker (0.25f), 0.0f, static_cast<float> (getHeight()), false);
    graphics.setGradientFill (gradient);
    graphics.fillAll();

    auto dropArea = getLocalBounds().reduced (20).removeFromTop (148).withTrimmedTop (42);
    graphics.setColour (dragActive ? accent.withAlpha (0.22f) : panel);
    graphics.fillRoundedRectangle (dropArea.toFloat(), 12.0f);
    graphics.setColour (dragActive ? accent : secondary.withAlpha (0.5f));
    graphics.drawRoundedRectangle (dropArea.toFloat(), 12.0f, dragActive ? 2.0f : 1.0f);

    auto mixerArea = getLocalBounds().reduced (20).withTrimmedTop (245).withTrimmedBottom (65);
    graphics.setColour (panel.withAlpha (0.72f));
    graphics.fillRoundedRectangle (mixerArea.toFloat(), 12.0f);
}

void StemForgeAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced (20);
    auto header = area.removeFromTop (42);
    titleLabel.setBounds (header.removeFromLeft (230));
    browseButton.setBounds (header.removeFromRight (110).reduced (2));

    auto drop = area.removeFromTop (106).reduced (12, 8);
    sourceLabel.setBounds (drop.removeFromTop (32));
    statusLabel.setBounds (drop.removeFromTop (30));
    progressBar.setBounds (drop.removeFromTop (10).reduced (60, 1));

    area.removeFromTop (8);
    auto transport = area.removeFromTop (58);
    playButton.setBounds (transport.removeFromLeft (76).reduced (2, 10));
    stopButton.setBounds (transport.removeFromLeft (76).reduced (2, 10));
    timeLabel.setBounds (transport.removeFromRight (110).reduced (4, 10));
    positionSlider.setBounds (transport.reduced (10, 9));

    auto mixer = area.removeFromTop (juce::jmin (area.getHeight() - 55, 6 * 48 + 18)).reduced (12, 10);
    const auto rowHeight = juce::jmax (42, mixer.getHeight() / 6);
    for (std::size_t index = 0; index < stemforge::stemCount; ++index)
    {
        auto row = mixer.removeFromTop (rowHeight);
        stemLabels[index].setBounds (row.removeFromLeft (90));
        soloButtons[index].setBounds (row.removeFromRight (42).reduced (3, 6));
        muteButtons[index].setBounds (row.removeFromRight (42).reduced (3, 6));
        gainSliders[index].setBounds (row.reduced (4, 5));
    }

    auto footer = area.removeFromBottom (48);
    exportButton.setBounds (footer.removeFromLeft (140).reduced (2, 6));
    reprocessButton.setBounds (footer.removeFromLeft (110).reduced (2, 6));
    cancelButton.setBounds (footer.removeFromLeft (90).reduced (2, 6));
    deleteCacheButton.setBounds (footer.removeFromRight (120).reduced (2, 6));
}

bool StemForgeAudioProcessorEditor::isSupportedAudioFile (const juce::File& file)
{
    return file.hasFileExtension ("wav;flac;mp3");
}

bool StemForgeAudioProcessorEditor::isInterestedInFileDrag (const juce::StringArray& files)
{
    return files.size() == 1 && isSupportedAudioFile (juce::File (files[0]));
}

void StemForgeAudioProcessorEditor::fileDragEnter (const juce::StringArray&, int, int)
{
    dragActive = true;
    repaint();
}

void StemForgeAudioProcessorEditor::fileDragExit (const juce::StringArray&)
{
    dragActive = false;
    repaint();
}

void StemForgeAudioProcessorEditor::filesDropped (const juce::StringArray& files, int, int)
{
    dragActive = false;
    repaint();
    if (files.size() == 1)
        processor.startSeparation (juce::File (files[0]));
}

void StemForgeAudioProcessorEditor::chooseSourceFile()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Choose a song", juce::File {}, "*.wav;*.flac;*.mp3");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer<StemForgeAudioProcessorEditor> (this)] (const juce::FileChooser& chooser)
    {
        if (safe != nullptr && chooser.getResult().existsAsFile())
            safe->processor.startSeparation (chooser.getResult());
    });
}

void StemForgeAudioProcessorEditor::chooseExportDirectory()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Export synchronized stems", juce::File {}, juce::String {});
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [safe = juce::Component::SafePointer<StemForgeAudioProcessorEditor> (this)] (const juce::FileChooser& chooser)
    {
        if (safe == nullptr || ! chooser.getResult().isDirectory())
            return;
        juce::String error;
        if (! safe->processor.exportStems (chooser.getResult(), error))
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", error);
        else
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export complete",
                                                     "Six synchronized 32-bit float WAV files were exported.");
    });
}

void StemForgeAudioProcessorEditor::updateMix (const std::size_t index)
{
    stemforge::StemMixState state;
    state.gain = juce::Decibels::decibelsToGain (static_cast<float> (gainSliders[index].getValue()), -60.0f);
    state.muted = muteButtons[index].getToggleState();
    state.solo = soloButtons[index].getToggleState();
    processor.setStemMixState (index, state);
}

juce::String StemForgeAudioProcessorEditor::formatTime (const double seconds)
{
    const auto total = juce::jmax (0, juce::roundToInt (seconds));
    return juce::String (total / 60).paddedLeft ('0', 2) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}

void StemForgeAudioProcessorEditor::timerCallback()
{
    refreshFromProcessor();
    displayedProgress = processor.getProgress();
    const auto duration = processor.previewDuration();
    const auto position = processor.previewPosition();
    positionSlider.setRange (0.0, juce::jmax (1.0, duration), 0.001);
    if (! positionSlider.isMouseButtonDown())
        positionSlider.setValue (position, juce::dontSendNotification);
    timeLabel.setText (formatTime (position) + " / " + formatTime (duration), juce::dontSendNotification);
    playButton.setButtonText (processor.isPreviewPlaying() ? "Playing" : "Play");
}

void StemForgeAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshFromProcessor();
}

void StemForgeAudioProcessorEditor::refreshFromProcessor()
{
    const auto source = processor.getSourceName();
    sourceLabel.setText (source.isEmpty() ? "Drop a song here" : source, juce::dontSendNotification);
    statusLabel.setText (processor.getStatus(), juce::dontSendNotification);
    displayedProgress = processor.getProgress();
    const auto hasStems = processor.hasStems();
    const auto separating = processor.isSeparating();
    playButton.setEnabled (hasStems);
    stopButton.setEnabled (hasStems);
    exportButton.setEnabled (hasStems);
    deleteCacheButton.setEnabled (hasStems && ! separating);
    reprocessButton.setEnabled (processor.getSourceFile().existsAsFile() && ! separating);
    cancelButton.setEnabled (separating);
    browseButton.setEnabled (! separating);
}
