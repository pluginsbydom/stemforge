#include "StemBands.h"
#include "LookAndFeel.h"

namespace stemforge
{
namespace
{
constexpr double dimSeconds = 0.12;
constexpr double forgeDuration = 0.7;
constexpr double growDuration = 0.45;
constexpr double growStagger = 0.05;
constexpr double growTotal = growDuration + growStagger * (static_cast<double> (stemCount) - 1.0);

// Less than 1, so quiet stems stay visible.
constexpr float loudnessCurve = 0.6f;
constexpr float waveHeight = 0.86f;

float easeOut (const double fraction)
{
    return 1.0f - std::pow (1.0f - static_cast<float> (juce::jlimit (0.0, 1.0, fraction)), 3.0f);
}

float edgeOf (const juce::Rectangle<float> area, const std::size_t index)
{
    return std::round (area.getY() + area.getHeight() * static_cast<float> (index) / static_cast<float> (stemCount));
}
}

StemBands::StemBands()
{
    setTitle ("Waveforms");
    setDescription ("Click or drag to move the song position.");
    finishAnimations();
}

void StemBands::setGeometry (const Geometry& newGeometry)
{
    if (newGeometry == geometry)
        return;
    geometry = newGeometry;
    rebuildWaves();
    repaint();
}

void StemBands::setShape (const Shape newShape)
{
    if (newShape == shape)
        return;
    shape = newShape;
    finishAnimations();
    repaint();
}

void StemBands::setBright (const bool shouldBeBright)
{
    if (std::exchange (bright, shouldBeBright) != shouldBeBright)
        repaint();
}

void StemBands::setProgress (const std::optional<double> fraction)
{
    if (std::exchange (progress, fraction) != fraction)
        repaint();
}

void StemBands::setMix (const std::array<StemMixState, stemCount>& newMix)
{
    const auto anySolo = std::any_of (newMix.begin(), newMix.end(), [] (const auto& stem) { return stem.solo; });
    const auto old = std::exchange (mix, newMix);
    for (std::size_t index = 0; index < stemCount; ++index)
    {
        const auto audible = ! mix[index].muted && (! anySolo || mix[index].solo);
        dimTargets[index] = audible ? 0.0f : 1.0f;
        if (old[index].gain != mix[index].gain)
            repaint();
    }
    if (shape == Shape::ingot || ! animationsEnabled())
        dims = dimTargets;
}

void StemBands::setPeaks (std::shared_ptr<const StemPeaks> newPeaks)
{
    if (std::exchange (peaks, newPeaks) == newPeaks)
        return;
    rebuildWaves();
    repaint();
}

bool StemBands::setPosition (const double fraction)
{
    const auto before = playheadX();
    position = juce::jlimit (0.0, 1.0, fraction);
    const auto after = playheadX();
    if (before == after)
        return false;
    repaint (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (before, after) - 4.0f, waveArea().getY(),
                                                         juce::jmax (before, after) + 4.0f, waveArea().getBottom())
                 .getSmallestIntegerContainer());
    return true;
}

void StemBands::finishAnimations()
{
    forgeSeconds = forgeDuration;
    growSeconds = growTotal;
    dims = dimTargets;
}

void StemBands::forge()
{
    if (! animationsEnabled())
        return;
    forgeSeconds = 0.0;
    growSeconds = 0.0;
    repaint();
}

bool StemBands::isAnimating() const
{
    return forgeSeconds < forgeDuration || (peaks != nullptr && growSeconds < growTotal) || dims != dimTargets;
}

void StemBands::advance (const double seconds)
{
    if (! isAnimating())
        return;
    if (forgeSeconds < forgeDuration || growSeconds < growTotal)
        repaint();
    forgeSeconds = juce::jmin (forgeDuration, forgeSeconds + seconds);
    if (peaks != nullptr)
        growSeconds = juce::jmin (growTotal, growSeconds + seconds);

    const auto step = static_cast<float> (seconds / dimSeconds);
    for (std::size_t index = 0; index < stemCount; ++index)
    {
        if (dims[index] == dimTargets[index])
            continue;
        dims[index] = dims[index] < dimTargets[index] ? juce::jmin (dimTargets[index], dims[index] + step)
                                                      : juce::jmax (dimTargets[index], dims[index] - step);
        const auto area = colourArea();
        const auto top = edgeOf (area, index);
        repaint (area.withTop (top).withBottom (edgeOf (area, index + 1)).getSmallestIntegerContainer());
    }
}

float StemBands::forged() const
{
    return shape == Shape::bands ? easeOut (forgeSeconds / forgeDuration) : 0.0f;
}

float StemBands::growth (const std::size_t index) const
{
    return easeOut ((growSeconds - growStagger * static_cast<double> (index)) / growDuration);
}

juce::Colour StemBands::bandColour (const std::size_t index) const
{
    auto colour = palette::bands[index];
    if (shape == Shape::bands)
        colour = colour.interpolatedWith (palette::ground, palette::dimAmount * dims[index]);
    return bright ? colour.interpolatedWith (juce::Colours::white, 0.25f) : colour;
}

juce::Rectangle<float> StemBands::colourArea() const
{
    const auto from = geometry.ingot.toFloat();
    const auto to = geometry.bands.toFloat();
    const auto amount = forged();
    return juce::Rectangle<float>::leftTopRightBottom (to.getX(), juce::jmap (amount, from.getY(), to.getY()),
                                                       to.getRight(), juce::jmap (amount, from.getBottom(), to.getBottom()));
}

juce::Rectangle<float> StemBands::waveArea() const
{
    return colourArea().withLeft (static_cast<float> (geometry.waveLeft));
}

float StemBands::playheadX() const
{
    const auto area = waveArea();
    // In half pixels, so a playing song repaints only when the line really moves.
    return area.getX() + 0.5f * std::round (2.0f * static_cast<float> (position) * area.getWidth());
}

// One point per pixel across, and from -1 to 1 down.
void StemBands::rebuildWaves()
{
    for (auto& wave : waves)
        wave.clear();
    const auto width = geometry.bands.getRight() - geometry.waveLeft;
    if (peaks == nullptr || width <= 0)
        return;

    auto loudest = 0.0001f;
    for (const auto& columns : *peaks)
        loudest = juce::jmax (loudest, *std::max_element (columns.begin(), columns.end()));

    std::vector<float> heights (static_cast<std::size_t> (width));
    for (std::size_t index = 0; index < stemCount; ++index)
    {
        const auto& columns = (*peaks)[index];
        for (int x = 0; x < width; ++x)
        {
            const auto first = columns.begin() + x * peakColumns / width;
            const auto last = columns.begin() + juce::jmax (x * peakColumns / width + 1, (x + 1) * peakColumns / width);
            heights[static_cast<std::size_t> (x)] = std::pow (*std::max_element (first, last) / loudest, loudnessCurve);
        }

        auto& wave = waves[index];
        wave.startNewSubPath (0.0f, 0.0f);
        for (int x = 0; x < width; ++x)
            wave.lineTo (static_cast<float> (x) + 0.5f, -heights[static_cast<std::size_t> (x)]);
        wave.lineTo (static_cast<float> (width), 0.0f);
        for (int x = width; --x >= 0;)
            wave.lineTo (static_cast<float> (x) + 0.5f, heights[static_cast<std::size_t> (x)]);
        wave.closeSubPath();
    }
}

void StemBands::paint (juce::Graphics& graphics)
{
    const auto area = colourArea();
    paintColour (graphics, area);

    if (progress.has_value())
    {
        graphics.setColour (palette::ground.withAlpha (palette::dimAmount));
        graphics.fillRect (area.withLeft (std::round (area.getX() + area.getWidth() * static_cast<float> (*progress))));
    }
    if (shape == Shape::ingot)
        return;

    for (std::size_t index = 0; index < stemCount; ++index)
        paintWave (graphics, waveArea().withTop (edgeOf (area, index)).withBottom (edgeOf (area, index + 1)), index);

    const auto x = playheadX();
    graphics.setColour (palette::ink.withAlpha (forged()));
    graphics.fillRect (x - 2.0f, area.getY(), 4.0f, area.getHeight());
    graphics.setColour (palette::mist.withAlpha (forged()));
    graphics.fillRect (x - 1.0f, area.getY(), 2.0f, area.getHeight());
}

void StemBands::paintColour (juce::Graphics& graphics, const juce::Rectangle<float> area) const
{
    // How far each color reaches into its neighbor, in bands.
    const auto reach = 0.9f * (1.0f - forged());
    if (reach > 0.001f)
    {
        juce::ColourGradient gradient (bandColour (0), area.getTopLeft(), bandColour (stemCount - 1), area.getBottomLeft(), false);
        constexpr int stops = 96;
        for (int stop = 1; stop < stops; ++stop)
        {
            const auto height = static_cast<float> (stop) / static_cast<float> (stops);
            auto colour = bandColour (0);
            for (std::size_t index = 1; index < stemCount; ++index)
            {
                const auto past = height * static_cast<float> (stemCount) - static_cast<float> (index);
                const auto share = juce::jlimit (0.0f, 1.0f, 0.5f + 0.5f * past / reach);
                colour = colour.interpolatedWith (bandColour (index), share * share * (3.0f - 2.0f * share));
            }
            gradient.addColour (height, colour);
        }
        graphics.setGradientFill (gradient);
        graphics.fillRect (area);
        return;
    }

    // Each band also fills below itself, so no seam shows where an edge falls between two pixels.
    for (std::size_t index = 0; index < stemCount; ++index)
    {
        graphics.setColour (bandColour (index));
        graphics.fillRect (area.withTop (edgeOf (area, index)));
    }
}

void StemBands::paintWave (juce::Graphics& graphics, const juce::Rectangle<float> band, const std::size_t index) const
{
    if (! graphics.getClipBounds().toFloat().intersects (band))
        return;

    const juce::Graphics::ScopedSaveState state (graphics);
    graphics.reduceClipRegion (band.getSmallestIntegerContainer());
    // Opaque, because the wave and the line along its middle overlap.
    const auto colour = palette::ink.interpolatedWith (palette::bands[index].interpolatedWith (palette::ground, 0.35f), dims[index]);
    const auto height = 0.5f * waveHeight * band.getHeight() * growth (index) * std::pow (mix[index].gain, loudnessCurve);
    const auto transform = juce::AffineTransform::scale (1.0f, height).translated (band.getX(), band.getCentreY());
    const auto line = juce::Rectangle<float> (band.getX(), band.getCentreY() - 0.5f, band.getWidth(), 1.0f);

    for (const auto played : { true, false })
    {
        const juce::Graphics::ScopedSaveState half (graphics);
        graphics.reduceClipRegion ((played ? band.withRight (playheadX()) : band.withLeft (playheadX())).toNearestIntEdges());
        graphics.setColour (played ? colour : bandColour (index).interpolatedWith (colour, 0.55f));
        graphics.fillRect (line);
        graphics.fillPath (waves[index], transform);
    }
}

bool StemBands::hitTest (const int x, const int y)
{
    return shape == Shape::bands && waveArea().contains (juce::Point<int> (x, y).toFloat());
}

void StemBands::mouseDown (const juce::MouseEvent& event)
{
    const auto area = waveArea();
    if (onSeek != nullptr && area.getWidth() > 0.0f)
        onSeek (juce::jlimit (0.0, 1.0, static_cast<double> ((event.position.x - area.getX()) / area.getWidth())));
}

void StemBands::mouseDrag (const juce::MouseEvent& event)
{
    mouseDown (event);
}
}
