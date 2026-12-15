#include <JuceHeader.h>
#include <iostream>
#define REQUIRE(condition) do { if (!(condition)) { std::cerr << "Check failed at line " << __LINE__ << std::endl; return 1; } } while (false)
#include "../src/SafePaths.h"
#include "../src/StemMixer.h"
#include "../src/StemPeaks.h"

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int blockSize = 480;
constexpr float stemLevel = 0.1f;

bool writeStem (const juce::File& file, const juce::AudioBuffer<float>& audio)
{
    file.deleteFile();
    std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
    if (stream == nullptr)
        return false;
    const auto writer = juce::WavAudioFormat().createWriterFor (
        stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (2).withBitsPerSample (24));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
}

float renderedPeak (stemforge::StemMixer& mixer)
{
    juce::AudioBuffer<float> block (2, blockSize);
    mixer.renderNextBlock (block);
    return block.getMagnitude (0, blockSize);
}

bool near (const float actual, const float expected) { return std::abs (actual - expected) < 0.01f; }

template <typename Function>
double millisecondsFor (Function&& function)
{
    const auto start = juce::Time::getMillisecondCounterHiRes();
    function();
    return juce::Time::getMillisecondCounterHiRes() - start;
}

int testTypes()
{
    static_assert (stemforge::stemCount == 6);
    REQUIRE (juce::String (stemforge::stemNames[0]) == "vocals");
    REQUIRE (juce::String (stemforge::stemNames[5]) == "other");
    REQUIRE (stemforge::displayName (0) == "Vocals");

    const stemforge::StemMixState defaultState;
    REQUIRE (defaultState.gain == 1.0f);
    REQUIRE (! defaultState.muted);
    REQUIRE (! defaultState.solo);
    REQUIRE (std::atomic<stemforge::StemMixState> {}.is_lock_free());
    return 0;
}

stemforge::SeparationResult stemsIn (const juce::File& folder, const double seconds)
{
    stemforge::SeparationResult result;
    result.manifestFile = folder.getChildFile ("stems.json");
    result.manifestFile.replaceWithText ("{}");
    result.durationSeconds = seconds;
    for (std::size_t index = 0; index < stemforge::stemCount; ++index)
        result.stems[index] = { stemforge::stemNames[index],
                                folder.getChildFile (juce::String (stemforge::stemNames[index]) + ".wav") };
    return result;
}

int testMixer (const juce::File& folder)
{
    const auto result = stemsIn (folder, 2.0);
    juce::AudioBuffer<float> constant (2, static_cast<int> (sampleRate) * 2);
    for (int channel = 0; channel < 2; ++channel)
        juce::FloatVectorOperations::fill (constant.getWritePointer (channel), stemLevel, constant.getNumSamples());
    for (const auto& stem : result.stems)
        REQUIRE (writeStem (stem.file, constant));

    stemforge::StemMixer mixer;
    mixer.prepareToPlay (blockSize, sampleRate);
    REQUIRE (! mixer.hasStems());

    juce::String error;
    REQUIRE (mixer.load (result, error));
    REQUIRE (mixer.hasStems());
    REQUIRE (renderedPeak (mixer) == 0.0f);

    mixer.play();
    REQUIRE (mixer.isPlaying());
    renderedPeak (mixer);
    REQUIRE (near (renderedPeak (mixer), 6.0f * stemLevel));

    mixer.setMixState (0, { 1.0f, true, false });
    REQUIRE (near (renderedPeak (mixer), 5.0f * stemLevel));
    mixer.setMixState (1, { 0.5f, false, true });
    REQUIRE (near (renderedPeak (mixer), 0.5f * stemLevel));

    // The first block after Stop fades out; the rest are silent, and Play resumes where it stopped.
    mixer.stop();
    REQUIRE (! mixer.isPlaying());
    juce::AudioBuffer<float> fade (2, blockSize);
    mixer.renderNextBlock (fade);
    REQUIRE (fade.getMagnitude (0, 16) > 0.04f);
    REQUIRE (fade.getMagnitude (256, blockSize - 256) == 0.0f);
    REQUIRE (renderedPeak (mixer) == 0.0f);
    const auto stoppedAt = mixer.positionSeconds();
    REQUIRE (stoppedAt > 0.0);
    mixer.play();
    REQUIRE (std::abs (mixer.positionSeconds() - stoppedAt) < 0.001);
    REQUIRE (near (renderedPeak (mixer), 0.5f * stemLevel));

    // Playing to the end stops by itself; Play then starts over.
    for (int block = 0; block < 1000 && mixer.isPlaying(); ++block)
    {
        renderedPeak (mixer);
        juce::Thread::sleep (3); // slower than the disk reader, which pauses playback when it falls behind
    }
    REQUIRE (! mixer.isPlaying());
    mixer.play();
    REQUIRE (mixer.isPlaying());
    REQUIRE (mixer.positionSeconds() < 0.1);

    const auto exported = folder.getChildFile ("exported");
    REQUIRE (mixer.exportTo (exported, error));
    REQUIRE (exported.getNumberOfChildFiles (juce::File::findFiles, "*.wav") == 6);

    // Nothing renders from here on, as when a host has stopped audio: neither call may wait for it.
    REQUIRE (millisecondsFor ([&] { mixer.stop(); }) < 100.0);
    mixer.play();
    REQUIRE (millisecondsFor ([&] { mixer.unload(); }) < 500.0);
    REQUIRE (! mixer.hasStems());
    REQUIRE (renderedPeak (mixer) == 0.0f);
    return 0;
}

int testPeaks (const juce::File& folder)
{
    // Half a second of silence, then half a second of sound.
    const auto result = stemsIn (folder, 1.0);
    juce::AudioBuffer<float> audio (2, static_cast<int> (sampleRate));
    audio.clear();
    const auto half = audio.getNumSamples() / 2;
    juce::FloatVectorOperations::fill (audio.getWritePointer (1, half), -stemLevel, half);
    for (const auto& stem : result.stems)
        REQUIRE (writeStem (stem.file, audio));

    stemforge::StemPeakLoader loader;
    loader.load (result);
    for (int wait = 0; wait < 1000 && loader.peaks() == nullptr; ++wait)
        juce::Thread::sleep (5);
    const auto peaks = loader.peaks();
    REQUIRE (peaks != nullptr);
    for (const auto& columns : *peaks)
    {
        REQUIRE (columns.size() == stemforge::peakColumns);
        REQUIRE (columns.front() == 0.0f);
        REQUIRE (columns[stemforge::peakColumns / 2 - 1] == 0.0f);
        REQUIRE (near (columns[stemforge::peakColumns / 2], stemLevel));
        REQUIRE (near (columns.back(), stemLevel));
    }

    // Clearing ends the reading at once, so the files can be deleted.
    loader.load (result);
    loader.clear();
    REQUIRE (loader.peaks() == nullptr);
    for (const auto& stem : result.stems)
        REQUIRE (stem.file.deleteFile());
    return 0;
}

// The first two stems cancel out exactly, so any sound means a seek left them at different places.
int testSeeksKeepStemsTogether (const juce::File& folder)
{
    const auto result = stemsIn (folder, 20.0);
    juce::Random random (1);
    juce::AudioBuffer<float> noise (2, static_cast<int> (sampleRate) * 20);
    for (int channel = 0; channel < 2; ++channel)
        for (int sample = 0; sample < noise.getNumSamples(); ++sample)
            noise.setSample (channel, sample, random.nextFloat() - 0.5f);
    for (const auto& stem : result.stems)
        REQUIRE (writeStem (stem.file, noise));
    noise.applyGain (-1.0f);
    REQUIRE (writeStem (result.stems[1].file, noise));

    stemforge::StemMixer mixer;
    mixer.prepareToPlay (blockSize, sampleRate);
    juce::String error;
    REQUIRE (mixer.load (result, error));
    for (std::size_t index = 2; index < stemforge::stemCount; ++index)
        mixer.setMixState (index, { 1.0f, true, false });

    mixer.play();
    for (int seek = 0; seek < 60; ++seek)
    {
        mixer.setPositionSeconds (random.nextDouble() * 18.0);
        for (int block = 0; block < 10; ++block)
        {
            REQUIRE (renderedPeak (mixer) < 0.0001f);
            juce::Thread::sleep (3);
        }
    }
    mixer.setMixState (1, { 1.0f, true, false });
    REQUIRE (renderedPeak (mixer) > 0.1f);
    return 0;
}
}

int testSafePaths()
{
    using namespace stemforge;
#if JUCE_WINDOWS
    const juce::String drive = "C:\\";
#else
    const juce::String drive = "/";
#endif
    const juce::File root (drive + "cache");
    for (const auto* path : { "\\\\server\\share\\manifest.json", "//server/share/manifest.json", "\\/server\\share\\manifest.json",
                              " \\\\server\\share\\manifest.json", "\\\\?\\UNC\\server\\share\\manifest.json", "manifest.json", "" })
    {
        REQUIRE (localFileFromProject (path) == juce::File());
        REQUIRE (cachedManifestFromProject (path, root) == juce::File());
    }
#if ! JUCE_WINDOWS
    for (const auto* path : { "/net/server/share/manifest.json", "/cache/../net/server/manifest.json", "/Network/Servers/server/manifest.json",
                              "~/manifest.json", "C:\\cache\\abc\\manifest.json" })
        REQUIRE (localFileFromProject (path) == juce::File());
#endif
    REQUIRE (localFileFromProject (drive + "Music/song.wav") == juce::File (drive + "Music").getChildFile ("song.wav"));
    REQUIRE (cachedManifestFromProject (drive + "cache/abc/manifest.json", root) == root.getChildFile ("abc").getChildFile ("manifest.json"));
    REQUIRE (cachedManifestFromProject (drive + "cache/../other/manifest.json", root) == juce::File());
    REQUIRE (cachedManifestFromProject (drive + "other/manifest.json", root) == juce::File());
    REQUIRE (cachedManifestFromProject (drive + "cache/abc/other.json", root) == juce::File());
    return 0;
}

int main()
{
    if (testSafePaths() != 0)
        return 1;

    const juce::ScopedJuceInitialiser_GUI juceRuntime;
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
        .getNonexistentChildFile ("stemforge-native-tests", {}, false);
    REQUIRE (folder.createDirectory());
    const auto failed = testTypes() != 0 || testMixer (folder) != 0 || testPeaks (folder) != 0
                     || testSeeksKeepStemsTogether (folder) != 0;
    folder.deleteRecursively();
    return failed ? 1 : 0;
}
