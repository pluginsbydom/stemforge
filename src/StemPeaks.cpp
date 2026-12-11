#include "StemPeaks.h"

namespace stemforge
{
StemPeakLoader::StemPeakLoader() : juce::Thread ("StemForge waveform reader") {}
StemPeakLoader::~StemPeakLoader() { clear(); }

void StemPeakLoader::load (const SeparationResult& result)
{
    clear();
    source = result;
    startThread (Priority::low);
}

void StemPeakLoader::clear()
{
    stopThread (-1);
    const juce::ScopedLock scope (lock);
    finished = nullptr;
}

std::shared_ptr<const StemPeaks> StemPeakLoader::peaks() const
{
    const juce::ScopedLock scope (lock);
    return finished;
}

void StemPeakLoader::run()
{
    auto result = std::make_shared<StemPeaks>();
    for (std::size_t index = 0; index < stemCount; ++index)
    {
        const std::unique_ptr<juce::AudioFormatReader> reader (
            juce::WavAudioFormat().createReaderFor (source.stems[index].file.createInputStream().release(), true));
        if (reader == nullptr)
            return;

        // The position bar runs over the song's length, so the waveform must too.
        const auto length = juce::jmax (1.0, source.durationSeconds * reader->sampleRate);
        auto& columns = (*result)[index];
        columns.resize (static_cast<std::size_t> (peakColumns));
        for (int column = 0; column < peakColumns; ++column)
        {
            if (threadShouldExit())
                return;
            const auto start = static_cast<juce::int64> (length * column / peakColumns);
            const auto end = juce::jmin (reader->lengthInSamples,
                                         juce::jmax (start + 1, static_cast<juce::int64> (length * (column + 1) / peakColumns)));
            if (start >= end)
                break;

            std::array<juce::Range<float>, 2> levels;
            reader->readMaxLevels (start, end - start, levels.data(), juce::jmin (2, static_cast<int> (reader->numChannels)));
            for (const auto& level : levels)
                columns[static_cast<std::size_t> (column)] = juce::jmax (columns[static_cast<std::size_t> (column)],
                                                                         -level.getStart(), level.getEnd());
        }
    }

    const juce::ScopedLock scope (lock);
    finished = std::move (result);
}
}
