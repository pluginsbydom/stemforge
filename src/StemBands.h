#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <JuceHeader.h>
#include "StemPeaks.h"

namespace stemforge
{
// The block of color. Until a song is split it is one smooth gradient, the ingot; then it is six
// bands with a waveform each.
class StemBands final : public juce::Component
{
public:
    enum class Shape { ingot, bands };

    struct Geometry
    {
        juce::Rectangle<int> ingot, bands;
        int waveLeft = 0;
        bool operator== (const Geometry& other) const
        {
            return ingot == other.ingot && bands == other.bands && waveLeft == other.waveLeft;
        }
    };

    StemBands();

    std::function<void (double fraction)> onSeek;

    void setGeometry (const Geometry&);
    void setShape (Shape);
    void setBright (bool);
    void setProgress (std::optional<double> fraction);
    void setMix (const std::array<StemMixState, stemCount>&);
    void setPeaks (std::shared_ptr<const StemPeaks>);
    // True if the playhead moved on screen.
    bool setPosition (double fraction);

    // Animates from the ingot to the bands.
    void forge();
    [[nodiscard]] bool isAnimating() const;
    void advance (double seconds);

    // How far the ingot has become bands, from 0 to 1.
    [[nodiscard]] float forged() const;
    [[nodiscard]] float dimness (std::size_t index) const { return dims[index]; }
    [[nodiscard]] juce::Colour bandColour (std::size_t index) const;

    void paint (juce::Graphics&) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;

private:
    [[nodiscard]] juce::Rectangle<float> colourArea() const;
    [[nodiscard]] juce::Rectangle<float> waveArea() const;
    [[nodiscard]] float growth (std::size_t index) const;
    [[nodiscard]] float playheadX() const;
    void finishAnimations();
    void rebuildWaves();
    void paintColour (juce::Graphics&, juce::Rectangle<float>) const;
    void paintWave (juce::Graphics&, juce::Rectangle<float> band, std::size_t index) const;

    Geometry geometry;
    Shape shape = Shape::ingot;
    bool bright = false;
    std::optional<double> progress;
    std::array<StemMixState, stemCount> mix;
    std::array<float, stemCount> dims {}, dimTargets {};
    std::shared_ptr<const StemPeaks> peaks;
    std::array<juce::Path, stemCount> waves;
    double position = 0.0;
    double forgeSeconds = 0.0, growSeconds = 0.0;
};
}
