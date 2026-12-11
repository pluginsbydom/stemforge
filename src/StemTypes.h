#pragma once

#include <array>
#include <JuceHeader.h>

namespace stemforge
{
constexpr std::size_t stemCount = 6;

enum class StemId : std::size_t
{
    vocals = 0,
    drums,
    bass,
    guitar,
    piano,
    other
};

inline constexpr std::array<const char*, stemCount> stemNames {
    "vocals", "drums", "bass", "guitar", "piano", "other"
};

inline juce::String displayName (const std::size_t index)
{
    return juce::String (stemNames.at (index)).replaceSection (0, 1,
        juce::String::charToString (juce::CharacterFunctions::toUpperCase (stemNames.at (index)[0])));
}

struct StemMixState
{
    float gain = 1.0f;
    bool muted = false;
    bool solo = false;
};

struct StemFile
{
    juce::String name;
    juce::File file;
};

struct SeparationResult
{
    juce::String jobId;
    juce::File sourceFile;
    juce::File manifestFile;
    std::array<StemFile, stemCount> stems;
    double sampleRate = 0.0;
    double durationSeconds = 0.0;
    bool cacheHit = false;

    [[nodiscard]] bool isUsable() const
    {
        if (! manifestFile.existsAsFile())
            return false;

        for (const auto& stem : stems)
            if (! stem.file.existsAsFile())
                return false;

        return true;
    }
};
}
