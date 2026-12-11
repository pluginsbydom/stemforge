#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "SafePaths.h"

namespace
{
stemforge::SeparationResult resultFromManifest (const juce::File& manifest,
                                                const juce::File& storedSource)
{
    stemforge::SeparationResult result;
    const auto parsed = juce::JSON::parse (manifest.loadFileAsString());
    auto* object = parsed.getDynamicObject();
    if (object == nullptr)
        return result;

    result.sourceFile = storedSource.existsAsFile()
        ? storedSource
        : juce::File (object->getProperty ("inputPath").toString());
    result.manifestFile = manifest;
    result.jobId = object->getProperty ("jobId").toString();
    result.sampleRate = static_cast<double> (object->getProperty ("sampleRate"));
    result.durationSeconds = static_cast<double> (object->getProperty ("duration"));
    result.cacheHit = true;

    if (auto* stems = object->getProperty ("stems").getArray())
    {
        for (const auto& item : *stems)
        {
            auto* stem = item.getDynamicObject();
            if (stem == nullptr)
                continue;
            const auto name = stem->getProperty ("name").toString();
            for (std::size_t index = 0; index < stemforge::stemCount; ++index)
                if (name == stemforge::stemNames[index])
                    result.stems[index] = { name, juce::File (stem->getProperty ("path").toString()) };
        }
    }
    return result;
}
}

StemForgeAudioProcessor::StemForgeAudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    worker.addListener (this);
}

StemForgeAudioProcessor::~StemForgeAudioProcessor()
{
    worker.removeListener (this);
    worker.cancelJob();
}

void StemForgeAudioProcessor::prepareToPlay (const double sampleRate, const int samplesPerBlock)
{
    mixer.prepareToPlay (samplesPerBlock, sampleRate);
}

void StemForgeAudioProcessor::releaseResources()
{
    mixer.releaseResources();
}

bool StemForgeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto output = layouts.getMainOutputChannelSet();
    return output == juce::AudioChannelSet::stereo();
}

void StemForgeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    mixer.renderNextBlock (buffer);
}

juce::AudioProcessorEditor* StemForgeAudioProcessor::createEditor()
{
    return new StemForgeAudioProcessorEditor (*this);
}

juce::File StemForgeAudioProcessor::cacheRoot() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("StemForge")
        .getChildFile ("cache");
}

bool StemForgeAudioProcessor::startSeparation (const juce::File& source, const bool forceReprocess)
{
    if (worker.isRunningJob() || ! source.existsAsFile())
        return false;

    currentSource = source;
    mixer.stop();
    updateStatus (0.01, "Starting local separation…");
    if (! worker.startJob (source, cacheRoot(), "auto", forceReprocess))
    {
        updateStatus (0.0, "Could not start separation. Check the cache folder and worker setup.", true);
        return false;
    }
    return true;
}

void StemForgeAudioProcessor::cancelSeparation()
{
    worker.cancelJob();
}

bool StemForgeAudioProcessor::deleteCurrentCache (juce::String& error)
{
    if (worker.isRunningJob())
    {
        error = "Cancel the active separation before deleting its cache.";
        return false;
    }

    const auto result = mixer.getCurrentResult();
    const auto directory = result.manifestFile.getParentDirectory();
    const auto root = cacheRoot();
    if (! directory.isAChildOf (root) || directory == root)
    {
        error = "The selected cache path is outside StemForge's cache root.";
        return false;
    }

    mixer.unload();
    if (directory.exists() && ! directory.deleteRecursively())
    {
        error = "Could not delete the cache directory.";
        return false;
    }
    updateStatus (0.0, "Cache deleted. Drop a song to separate it again.");
    return true;
}

bool StemForgeAudioProcessor::exportStems (const juce::File& directory, juce::String& error) const
{
    return mixer.exportTo (directory, error);
}

void StemForgeAudioProcessor::playPreview()                       { mixer.play(); sendChangeMessage(); }
void StemForgeAudioProcessor::stopPreview()                       { mixer.stop(); sendChangeMessage(); }
void StemForgeAudioProcessor::setPreviewPosition (double seconds) { mixer.setPositionSeconds (seconds); }
bool StemForgeAudioProcessor::isPreviewPlaying() const             { return mixer.isPlaying(); }
double StemForgeAudioProcessor::previewPosition() const            { return mixer.positionSeconds(); }
double StemForgeAudioProcessor::previewDuration() const            { return mixer.durationSeconds(); }
bool StemForgeAudioProcessor::hasStems() const                      { return mixer.hasStems(); }
stemforge::SeparationResult StemForgeAudioProcessor::getCurrentResult() const { return mixer.getCurrentResult(); }

void StemForgeAudioProcessor::setStemMixState (const std::size_t index, const stemforge::StemMixState state)
{
    mixer.setMixState (index, state);
}

stemforge::StemMixState StemForgeAudioProcessor::getStemMixState (const std::size_t index) const
{
    return mixer.getMixState (index);
}

double StemForgeAudioProcessor::getProgress() const
{
    const juce::ScopedLock lock (stateLock);
    return progress;
}

juce::String StemForgeAudioProcessor::getStatus() const
{
    const juce::ScopedLock lock (stateLock);
    return status;
}

bool StemForgeAudioProcessor::isStatusError() const
{
    const juce::ScopedLock lock (stateLock);
    return statusIsError;
}

juce::String StemForgeAudioProcessor::getSourceName() const
{
    const juce::ScopedLock lock (stateLock);
    return currentSource.getFileName();
}

juce::File StemForgeAudioProcessor::getSourceFile() const
{
    const juce::ScopedLock lock (stateLock);
    return currentSource;
}

bool StemForgeAudioProcessor::isSeparating() const
{
    return worker.isRunningJob();
}

void StemForgeAudioProcessor::updateStatus (const double fraction, const juce::String& message, const bool isError)
{
    {
        const juce::ScopedLock lock (stateLock);
        progress = juce::jlimit (0.0, 1.0, fraction);
        status = message;
        statusIsError = isError;
    }
    sendChangeMessage();
}

void StemForgeAudioProcessor::workerProgress (const double fraction, const juce::String& stage)
{
    updateStatus (fraction, stage);
}

void StemForgeAudioProcessor::workerCompleted (const stemforge::SeparationResult& result)
{
    juce::String error;
    if (! mixer.load (result, error))
    {
        updateStatus (0.0, error, true);
        return;
    }
    currentSource = result.sourceFile;
    updateStatus (1.0, result.cacheHit ? "Loaded stems from cache." : "Separation complete.");
}

void StemForgeAudioProcessor::workerFailed (const juce::String& message)
{
    updateStatus (0.0, message, message != "Separation cancelled.");
}

bool StemForgeAudioProcessor::restoreManifest (const juce::File& manifest, const juce::File& storedSource)
{
    const auto result = resultFromManifest (manifest, storedSource);
    juce::String error;
    if (! mixer.load (result, error))
        return false;
    currentSource = result.sourceFile;
    return true;
}

void StemForgeAudioProcessor::getStateInformation (juce::MemoryBlock& destinationData)
{
    juce::ValueTree state ("StemForgeState");
    const auto result = mixer.getCurrentResult();
    state.setProperty ("source", currentSource.getFullPathName(), nullptr);
    state.setProperty ("manifest", result.manifestFile.getFullPathName(), nullptr);

    for (std::size_t index = 0; index < stemforge::stemCount; ++index)
    {
        const auto mix = mixer.getMixState (index);
        juce::ValueTree child ("Stem");
        child.setProperty ("name", stemforge::stemNames[index], nullptr);
        child.setProperty ("gain", mix.gain, nullptr);
        child.setProperty ("muted", mix.muted, nullptr);
        child.setProperty ("solo", mix.solo, nullptr);
        state.addChild (child, -1, nullptr);
    }

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destinationData);
}

void StemForgeAudioProcessor::setStateInformation (const void* data, const int sizeInBytes)
{
    const auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName ("StemForgeState"))
        return;

    const auto state = juce::ValueTree::fromXml (*xml);
    currentSource = stemforge::localFileFromProject (state.getProperty ("source").toString());
    const auto manifestPath = state.getProperty ("manifest").toString();
    const auto manifest = stemforge::cachedManifestFromProject (manifestPath, cacheRoot());

    for (int childIndex = 0; childIndex < state.getNumChildren(); ++childIndex)
    {
        const auto child = state.getChild (childIndex);
        const auto name = child.getProperty ("name").toString();
        for (std::size_t stemIndex = 0; stemIndex < stemforge::stemCount; ++stemIndex)
        {
            if (name == stemforge::stemNames[stemIndex])
            {
                stemforge::StemMixState mix;
                mix.gain = static_cast<float> (child.getProperty ("gain", 1.0f));
                mix.muted = static_cast<bool> (child.getProperty ("muted", false));
                mix.solo = static_cast<bool> (child.getProperty ("solo", false));
                mixer.setMixState (stemIndex, mix);
            }
        }
    }

    if (manifest.existsAsFile() && restoreManifest (manifest, currentSource))
        updateStatus (1.0, currentSource.existsAsFile() ? "Restored cached stems." : "Restored stems; source file is missing.");
    else if (manifestPath.isNotEmpty())
        updateStatus (0.0, "Cached stems are missing. Relocate the source or separate it again.", true);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new StemForgeAudioProcessor();
}
