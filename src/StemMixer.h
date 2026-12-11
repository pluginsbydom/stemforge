#pragma once

#include <array>
#include <memory>
#include <JuceHeader.h>
#include "StemTypes.h"

namespace stemforge
{
class StemMixer final
{
public:
    StemMixer();
    ~StemMixer();

    void prepareToPlay (int samplesPerBlockExpected, double outputSampleRate);
    void releaseResources();
    void renderNextBlock (juce::AudioBuffer<float>& output);

    bool load (const SeparationResult& result, juce::String& error);
    void unload();

    void play();
    void stop();
    void setPositionSeconds (double seconds);
    [[nodiscard]] double positionSeconds() const;
    [[nodiscard]] double durationSeconds() const;
    [[nodiscard]] bool isPlaying() const;
    [[nodiscard]] bool hasStems() const;

    void setMixState (std::size_t stemIndex, StemMixState state);
    [[nodiscard]] StemMixState getMixState (std::size_t stemIndex) const;
    [[nodiscard]] SeparationResult getCurrentResult() const;

    bool exportTo (const juce::File& directory, juce::String& error) const;

private:
    juce::AudioFormatManager formatManager;
    juce::TimeSliceThread readAheadThread { "StemForge stem disk reader" };
    std::array<std::unique_ptr<juce::AudioFormatReaderSource>, stemCount> readerSources;
    std::array<juce::AudioTransportSource, stemCount> transports;
    std::array<StemMixState, stemCount> mixStates;
    SeparationResult currentResult;
    mutable juce::CriticalSection lock;
    double deviceSampleRate = 44100.0;
    int blockSize = 512;
    bool prepared = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemMixer)
};
}
