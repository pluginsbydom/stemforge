#include "StemMixer.h"

namespace stemforge
{
namespace
{
constexpr int channelsPerStem = 2;
constexpr int totalChannels = channelsPerStem * static_cast<int> (stemCount);

// All stems as one source, two channels each. One read-ahead buffer then serves them all: with one
// each, a stem whose buffer refills late after a seek stays behind the others.
class StemsSource final : public juce::PositionableAudioSource
{
public:
    using Sources = std::array<std::unique_ptr<juce::AudioFormatReaderSource>, stemCount>;
    explicit StemsSource (Sources stemSources) : sources (std::move (stemSources)) {}

    void prepareToPlay (int, double) override {}
    void releaseResources() override {}
    bool isLooping() const override { return false; }
    juce::int64 getNextReadPosition() const override { return sources.front()->getNextReadPosition(); }

    juce::int64 getTotalLength() const override
    {
        juce::int64 longest = 0;
        for (const auto& source : sources)
            longest = juce::jmax (longest, source->getTotalLength());
        return longest;
    }

    void setNextReadPosition (juce::int64 position) override
    {
        for (auto& source : sources)
            source->setNextReadPosition (position);
    }

    void getNextAudioBlock (const juce::AudioSourceChannelInfo& info) override
    {
        jassert (info.buffer->getNumChannels() == totalChannels);
        auto* const* channels = info.buffer->getArrayOfWritePointers();
        for (std::size_t index = 0; index < stemCount; ++index)
        {
            juce::AudioBuffer<float> stem (channels + index * channelsPerStem, channelsPerStem,
                                           info.startSample, info.numSamples);
            sources[index]->getNextAudioBlock (juce::AudioSourceChannelInfo (stem));
        }
    }

private:
    Sources sources;
};
}

StemMixer::StemMixer()
{
    formatManager.registerBasicFormats();
    readAheadThread.startThread (juce::Thread::Priority::normal);
}

StemMixer::~StemMixer()
{
    unload();
    readAheadThread.stopThread (3000);
}

void StemMixer::prepareToPlay (const int samplesPerBlockExpected, const double outputSampleRate)
{
    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    blockSize = juce::jmax (1, samplesPerBlockExpected);
    deviceSampleRate = outputSampleRate > 0.0 ? outputSampleRate : 44100.0;
    transport.prepareToPlay (blockSize, deviceSampleRate);
    scratch.setSize (totalChannels, blockSize);
    audioWasPlaying = false;
    prepared = true;
}

void StemMixer::releaseResources()
{
    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    transport.releaseResources();
    prepared = false;
}

void StemMixer::renderNextBlock (juce::AudioBuffer<float>& output)
{
    output.clear();
    const juce::ScopedTryLock audio (audioLock);
    if (! audio.isLocked() || ! loaded)
        return;

    const auto shouldPlay = playing.load();
    const auto fadeOut = audioWasPlaying && ! shouldPlay;
    audioWasPlaying = shouldPlay;
    if (! shouldPlay && ! fadeOut)
        return;

    std::array<StemMixState, stemCount> states;
    for (std::size_t index = 0; index < stemCount; ++index)
        states[index] = mixStates[index].load();
    const auto anySolo = std::any_of (states.begin(), states.end(),
                                      [] (const StemMixState& state) { return state.solo; });

    const auto numSamples = output.getNumSamples();
    scratch.setSize (totalChannels, numSamples, false, false, true);
    transport.getNextAudioBlock (juce::AudioSourceChannelInfo (&scratch, 0, numSamples));

    for (std::size_t index = 0; index < stemCount; ++index)
    {
        const auto audible = ! states[index].muted && (! anySolo || states[index].solo);
        if (! audible)
            continue;

        const auto firstChannel = static_cast<int> (index) * channelsPerStem;
        for (int channel = 0; channel < juce::jmin (channelsPerStem, output.getNumChannels()); ++channel)
            output.addFrom (channel, 0, scratch, firstChannel + channel, 0, numSamples, states[index].gain);
    }

    if (fadeOut)
    {
        const auto fadeSamples = juce::jmin (256, numSamples);
        output.applyGainRamp (0, fadeSamples, 1.0f, 0.0f);
        output.clear (fadeSamples, numSamples - fadeSamples);
    }
}

bool StemMixer::load (const SeparationResult& result, juce::String& error)
{
    if (! result.isUsable())
    {
        error = "One or more cached stem files are missing.";
        return false;
    }

    StemsSource::Sources newSources;
    auto sourceRate = 0.0;
    for (std::size_t index = 0; index < stemCount; ++index)
    {
        auto reader = std::unique_ptr<juce::AudioFormatReader> (formatManager.createReaderFor (result.stems[index].file));
        if (reader == nullptr)
        {
            error = "Could not open " + result.stems[index].file.getFileName() + ".";
            return false;
        }
        if (index > 0 && reader->sampleRate != sourceRate)
        {
            error = "The cached stems have different sample rates.";
            return false;
        }
        sourceRate = reader->sampleRate;
        newSources[index] = std::make_unique<juce::AudioFormatReaderSource> (reader.release(), true);
    }

    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    unload();
    stemsSource = std::make_unique<StemsSource> (std::move (newSources));
    transport.setSource (stemsSource.get(), 32768, &readAheadThread, sourceRate, totalChannels);
    if (prepared)
        transport.prepareToPlay (blockSize, deviceSampleRate);
    currentResult = result;
    loaded = true;
    return true;
}

void StemMixer::unload()
{
    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    playing.store (false);
    audioWasPlaying = false;
    loaded = false;
    transport.setSource (nullptr);
    stemsSource.reset();
    currentResult = {};
}

void StemMixer::play()
{
    const juce::ScopedLock control (controlLock);
    if (! loaded || isPlaying())
        return;

    const juce::ScopedLock audio (audioLock);
    if (positionSeconds() >= durationSeconds() - 0.01)
        transport.setPosition (0.0);
    transport.start();
    playing.store (true);
}

void StemMixer::stop()
{
    // AudioTransportSource::stop() sleeps until the audio thread answers, which freezes the
    // host when it is not rendering. The audio thread fades out and goes silent by itself.
    playing.store (false);
}

void StemMixer::setPositionSeconds (const double seconds)
{
    const juce::ScopedLock control (controlLock);
    const juce::ScopedLock audio (audioLock);
    const auto position = juce::jlimit (0.0, durationSeconds(), seconds);
    transport.setPosition (position);
}

double StemMixer::positionSeconds() const
{
    const juce::ScopedLock control (controlLock);
    return transport.getCurrentPosition();
}

double StemMixer::durationSeconds() const
{
    const juce::ScopedLock control (controlLock);
    return currentResult.durationSeconds;
}

bool StemMixer::isPlaying() const
{
    const juce::ScopedLock control (controlLock);
    return playing.load() && transport.isPlaying();
}

bool StemMixer::hasStems() const
{
    const juce::ScopedLock control (controlLock);
    return loaded;
}

void StemMixer::setMixState (const std::size_t stemIndex, const StemMixState state)
{
    if (stemIndex < stemCount)
        mixStates[stemIndex].store (state);
}

StemMixState StemMixer::getMixState (const std::size_t stemIndex) const
{
    return stemIndex < stemCount ? mixStates[stemIndex].load() : StemMixState {};
}

SeparationResult StemMixer::getCurrentResult() const
{
    const juce::ScopedLock control (controlLock);
    return currentResult;
}

bool StemMixer::exportTo (const juce::File& directory, juce::String& error) const
{
    const auto result = getCurrentResult();
    if (! result.isUsable())
    {
        error = "There are no complete stems to export.";
        return false;
    }
    if (! directory.createDirectory())
    {
        error = "Could not create the export directory.";
        return false;
    }

    for (const auto& stem : result.stems)
    {
        const auto target = directory.getChildFile (stem.file.getFileName());
        const auto temporary = directory.getNonexistentChildFile (target.getFileNameWithoutExtension() + "-copying", ".wav", false);
        if (! stem.file.copyFileTo (temporary))
        {
            error = "Could not copy " + stem.file.getFileName() + ".";
            temporary.deleteFile();
            return false;
        }
        if (target.exists() && ! target.deleteFile())
        {
            error = "Could not replace " + target.getFileName() + ".";
            temporary.deleteFile();
            return false;
        }
        if (! temporary.moveFileTo (target))
        {
            error = "Could not finalize " + target.getFileName() + ".";
            temporary.deleteFile();
            return false;
        }
    }
    return true;
}
}
