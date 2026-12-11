#pragma once

#include <JuceHeader.h>
#include "StemMixer.h"
#include "WorkerClient.h"

class StemForgeAudioProcessor final : public juce::AudioProcessor,
                                      private stemforge::WorkerClient::Listener,
                                      public juce::ChangeBroadcaster
{
public:
    StemForgeAudioProcessor();
    ~StemForgeAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destinationData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    bool startSeparation (const juce::File& source, bool forceReprocess = false);
    void cancelSeparation();
    bool deleteCurrentCache (juce::String& error);
    bool exportStems (const juce::File& directory, juce::String& error) const;

    void playPreview();
    void stopPreview();
    void setPreviewPosition (double seconds);
    [[nodiscard]] bool isPreviewPlaying() const;
    [[nodiscard]] double previewPosition() const;
    [[nodiscard]] double previewDuration() const;
    [[nodiscard]] bool hasStems() const;

    void setStemMixState (std::size_t index, stemforge::StemMixState state);
    [[nodiscard]] stemforge::StemMixState getStemMixState (std::size_t index) const;

    [[nodiscard]] double getProgress() const;
    [[nodiscard]] juce::String getStatus() const;
    [[nodiscard]] bool isStatusError() const;
    [[nodiscard]] juce::String getSourceName() const;
    [[nodiscard]] juce::File getSourceFile() const;
    [[nodiscard]] bool isSeparating() const;
    [[nodiscard]] stemforge::SeparationResult getCurrentResult() const;

private:
    void workerProgress (double fraction, const juce::String& stage) override;
    void workerCompleted (const stemforge::SeparationResult& result) override;
    void workerFailed (const juce::String& message) override;
    void updateStatus (double fraction, const juce::String& message, bool isError = false);
    bool restoreManifest (const juce::File& manifest, const juce::File& storedSource);
    juce::File cacheRoot() const;

    stemforge::WorkerClient worker;
    stemforge::StemMixer mixer;
    mutable juce::CriticalSection stateLock;
    double progress = 0.0;
    bool statusIsError = false;
    juce::String status { "Drop a WAV, FLAC, or MP3 file to begin." };
    juce::File currentSource;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemForgeAudioProcessor)
};
