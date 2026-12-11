#include "PluginEditor.h"

StemForgeAudioProcessorEditor::StemForgeAudioProcessorEditor (StemForgeAudioProcessor& owner)
    : AudioProcessorEditor (&owner), processor (owner)
{
    addAndMakeVisible (view);
    // After the view is added: only then does JUCE tell its controls about the new look.
    setLookAndFeel (&*lookAndFeel);

    view.onChooseFile = [this] { chooseSourceFile(); };
    view.onDrop = [this] (const juce::File& file) { processor.startSeparation (file); };
    view.onPlay = [this] { processor.playPreview(); };
    view.onPause = [this] { processor.stopPreview(); };
    view.onSeek = [this] (const double seconds) { processor.setPreviewPosition (seconds); };
    view.getPosition = [this] { return processor.previewPosition(); };
    view.onMixChanged = [this] (const std::size_t index, const stemforge::StemMixState mix)
    {
        processor.setStemMixState (index, mix);
    };
    view.onExport = [this] { chooseExportDirectory(); };
    view.onReprocess = [this]
    {
        const auto source = processor.getSourceFile();
        if (source.existsAsFile())
            processor.startSeparation (source, true);
    };
    view.onCancel = [this] { processor.cancelSeparation(); };
    view.onDeleteCache = [this] { confirmDeleteCache(); };

    setResizable (true, true);
    setResizeLimits (760, 560, 1400, 960);
    setSize (900, 640);

    processor.addChangeListener (this);
    refreshFromProcessor();
    startTimerHz (15);
}

StemForgeAudioProcessorEditor::~StemForgeAudioProcessorEditor()
{
    stopTimer();
    processor.removeChangeListener (this);
    setLookAndFeel (nullptr);
}

void StemForgeAudioProcessorEditor::resized()
{
    view.setBounds (getLocalBounds());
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
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Export failed", error,
                                                    {}, safe.getComponent());
        else
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, "Export complete",
                                                    "Six synchronized 32-bit float WAV files were exported.",
                                                    {}, safe.getComponent());
    });
}

void StemForgeAudioProcessorEditor::confirmDeleteCache()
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
            // Windows keeps a folder that holds an open file.
            safe->peakLoader.clear();
            safe->loadedPeaks.clear();
            juce::String error;
            if (! safe->processor.deleteCurrentCache (error))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Cache", error,
                                                        {}, safe.getComponent());
        }));
}

void StemForgeAudioProcessorEditor::timerCallback()
{
    refreshFromProcessor();
}

void StemForgeAudioProcessorEditor::changeListenerCallback (juce::ChangeBroadcaster*)
{
    refreshFromProcessor();
}

void StemForgeAudioProcessorEditor::refreshPeaks (const bool separating)
{
    // A running job replaces the files, so read them only between jobs.
    const auto result = separating ? stemforge::SeparationResult {} : processor.getCurrentResult();
    const auto wanted = result.jobId + result.manifestFile.getFullPathName();
    if (wanted == loadedPeaks)
        return;
    loadedPeaks = wanted;
    if (wanted.isEmpty())
        peakLoader.clear();
    else
        peakLoader.load (result);
}

void StemForgeAudioProcessorEditor::refreshFromProcessor()
{
    stemforge::ViewState state;
    state.sourceName = processor.getSourceName();
    state.status = processor.getStatus();
    state.statusIsError = processor.isStatusError();
    state.separating = processor.isSeparating();
    state.hasStems = processor.hasStems();
    state.canReprocess = processor.getSourceFile().existsAsFile();
    state.playing = processor.isPreviewPlaying();
    state.progress = processor.getProgress();
    state.position = processor.previewPosition();
    state.duration = processor.previewDuration();
    for (std::size_t index = 0; index < stemforge::stemCount; ++index)
        state.mix[index] = processor.getStemMixState (index);

    refreshPeaks (state.separating);
    state.peaks = peakLoader.peaks();
    view.setState (state);
}
