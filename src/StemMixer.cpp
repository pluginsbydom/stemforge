#include "StemMixer.h"

namespace stemforge
{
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
    const juce::ScopedLock scopedLock (lock);
    blockSize = juce::jmax (1, samplesPerBlockExpected);
    deviceSampleRate = outputSampleRate > 0.0 ? outputSampleRate : 44100.0;
    for (auto& transport : transports)
        transport.prepareToPlay (blockSize, deviceSampleRate);
    prepared = true;
}

void StemMixer::releaseResources()
{
    const juce::ScopedLock scopedLock (lock);
    for (auto& transport : transports)
        transport.releaseResources();
    prepared = false;
}

void StemMixer::renderNextBlock (juce::AudioBuffer<float>& output)
{
    output.clear();
    const juce::ScopedTryLock scopedLock (lock);
    if (! scopedLock.isLocked() || ! currentResult.isUsable())
        return;

    const auto anySolo = std::any_of (mixStates.begin(), mixStates.end(),
                                      [] (const StemMixState& state) { return state.solo; });
    juce::AudioBuffer<float> scratch (output.getNumChannels(), output.getNumSamples());

    for (std::size_t index = 0; index < stemCount; ++index)
    {
        scratch.clear();
        juce::AudioSourceChannelInfo info (&scratch, 0, scratch.getNumSamples());
        transports[index].getNextAudioBlock (info);

        const auto audible = ! mixStates[index].muted && (! anySolo || mixStates[index].solo);
        if (! audible)
            continue;

        for (int channel = 0; channel < output.getNumChannels(); ++channel)
            output.addFrom (channel, 0, scratch, channel, 0, scratch.getNumSamples(), mixStates[index].gain);
    }
}

bool StemMixer::load (const SeparationResult& result, juce::String& error)
{
    const juce::ScopedLock scopedLock (lock);
    if (! result.isUsable())
    {
        error = "One or more cached stem files are missing.";
        return false;
    }

    for (auto& transport : transports)
    {
        transport.stop();
        transport.setSource (nullptr);
    }
    for (auto& source : readerSources)
        source.reset();

    for (std::size_t index = 0; index < stemCount; ++index)
    {
        auto reader = std::unique_ptr<juce::AudioFormatReader> (formatManager.createReaderFor (result.stems[index].file));
        if (reader == nullptr)
        {
            error = "Could not open " + result.stems[index].file.getFileName() + ".";
            for (auto& transport : transports)
                transport.setSource (nullptr);
            for (auto& source : readerSources)
                source.reset();
            return false;
        }

        const auto sourceRate = reader->sampleRate;
        readerSources[index] = std::make_unique<juce::AudioFormatReaderSource> (reader.release(), true);
        transports[index].setSource (readerSources[index].get(), 32768, &readAheadThread, sourceRate, 2);
        if (prepared)
            transports[index].prepareToPlay (blockSize, deviceSampleRate);
    }

    currentResult = result;
    return true;
}

void StemMixer::unload()
{
    const juce::ScopedLock scopedLock (lock);
    for (auto& transport : transports)
    {
        transport.stop();
        transport.setSource (nullptr);
    }
    for (auto& source : readerSources)
        source.reset();
    currentResult = {};
}

void StemMixer::play()
{
    const juce::ScopedLock scopedLock (lock);
    if (! currentResult.isUsable())
        return;
    if (positionSeconds() >= durationSeconds() - 0.01)
        for (auto& transport : transports)
            transport.setPosition (0.0);
    for (auto& transport : transports)
        transport.start();
}

void StemMixer::stop()
{
    const juce::ScopedLock scopedLock (lock);
    for (auto& transport : transports)
        transport.stop();
}

void StemMixer::setPositionSeconds (const double seconds)
{
    const juce::ScopedLock scopedLock (lock);
    const auto position = juce::jlimit (0.0, durationSeconds(), seconds);
    for (auto& transport : transports)
        transport.setPosition (position);
}

double StemMixer::positionSeconds() const
{
    const juce::ScopedLock scopedLock (lock);
    return transports.front().getCurrentPosition();
}

double StemMixer::durationSeconds() const
{
    const juce::ScopedLock scopedLock (lock);
    return currentResult.durationSeconds;
}

bool StemMixer::isPlaying() const
{
    const juce::ScopedLock scopedLock (lock);
    return transports.front().isPlaying();
}

bool StemMixer::hasStems() const
{
    const juce::ScopedLock scopedLock (lock);
    return currentResult.isUsable();
}

void StemMixer::setMixState (const std::size_t stemIndex, const StemMixState state)
{
    if (stemIndex >= stemCount)
        return;
    const juce::ScopedLock scopedLock (lock);
    mixStates[stemIndex] = state;
}

StemMixState StemMixer::getMixState (const std::size_t stemIndex) const
{
    const juce::ScopedLock scopedLock (lock);
    return stemIndex < stemCount ? mixStates[stemIndex] : StemMixState {};
}

SeparationResult StemMixer::getCurrentResult() const
{
    const juce::ScopedLock scopedLock (lock);
    return currentResult;
}

bool StemMixer::exportTo (const juce::File& directory, juce::String& error) const
{
    const juce::ScopedLock scopedLock (lock);
    if (! currentResult.isUsable())
    {
        error = "There are no complete stems to export.";
        return false;
    }
    if (! directory.createDirectory())
    {
        error = "Could not create the export directory.";
        return false;
    }

    for (const auto& stem : currentResult.stems)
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
