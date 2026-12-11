#pragma once

#include <array>
#include <memory>
#include <vector>
#include <JuceHeader.h>
#include "StemTypes.h"

namespace stemforge
{
// The loudest sample in each of these equal parts of the song, for every stem.
constexpr int peakColumns = 2000;
using StemPeaks = std::array<std::vector<float>, stemCount>;

// Reads the stem files for drawing, on its own thread.
class StemPeakLoader final : private juce::Thread
{
public:
    StemPeakLoader();
    ~StemPeakLoader() override;

    void load (const SeparationResult&);

    // Forgets the peaks. When it returns, no stem file is open.
    void clear();

    // Null until every stem is read.
    [[nodiscard]] std::shared_ptr<const StemPeaks> peaks() const;

private:
    void run() override;

    SeparationResult source;
    mutable juce::CriticalSection lock;
    std::shared_ptr<const StemPeaks> finished;
};
}
