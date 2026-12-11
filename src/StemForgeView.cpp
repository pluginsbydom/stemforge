#include "StemForgeView.h"

namespace stemforge
{
namespace
{
constexpr int margin = 24;
constexpr int headerHeight = 64;
constexpr int footerHeight = 64;
constexpr int rulerHeight = 24;
constexpr int buttonHeight = 36;

int controlWidthFor (const int width)
{
    return juce::jlimit (320, 420, juce::roundToInt (static_cast<float> (width) * 0.38f));
}

bool isSupportedAudioFile (const juce::File& file)
{
    return file.hasFileExtension ("wav;flac;mp3");
}

juce::String formatTime (const double seconds)
{
    const auto total = juce::jmax (0, juce::roundToInt (seconds));
    return juce::String (total / 60).paddedLeft ('0', 2) + ":" + juce::String (total % 60).paddedLeft ('0', 2);
}

void styleLabel (juce::Label& label, const float size, const Weight weight, const juce::Colour colour)
{
    label.setFont (font (size, weight));
    label.setColour (juce::Label::textColourId, colour);
    label.setBorderSize ({});
    label.setInterceptsMouseClicks (false, false);
}

void setTextWithTooltip (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setTooltip (text);
}
}

void StemForgeView::SplitLabel::setSplit (const std::optional<float> x)
{
    if (std::exchange (split, x) != x)
        repaint();
}

void StemForgeView::SplitLabel::paint (juce::Graphics& graphics)
{
    if (! split.has_value())
    {
        juce::Label::paint (graphics);
        return;
    }
    const auto edge = juce::jlimit (0, getWidth(), juce::roundToInt (*split));
    for (const auto reached : { true, false })
    {
        const juce::Graphics::ScopedSaveState saved (graphics);
        if (graphics.reduceClipRegion (reached ? getLocalBounds().withRight (edge) : getLocalBounds().withLeft (edge)))
            StemForgeLookAndFeel::drawLabelText (graphics, *this, reached ? palette::ink : palette::mist);
    }
}

void StemForgeView::PlayButton::paintButton (juce::Graphics& graphics, const bool isOver, const bool isDown)
{
    getLookAndFeel().drawButtonBackground (graphics, *this, {}, isOver, isDown);
    graphics.setColour (StemForgeLookAndFeel::buttonTextColour (*this));

    const juce::Rectangle<float> icon (18.0f, static_cast<float> (getHeight()) * 0.5f - 6.0f, 10.0f, 12.0f);
    if (getButtonText() == "Play")
    {
        juce::Path triangle;
        triangle.addTriangle (icon.getTopLeft(), icon.getBottomLeft(), { icon.getRight() + 1.0f, icon.getCentreY() });
        graphics.fillPath (triangle);
    }
    else
    {
        graphics.fillRect (icon.withWidth (3.5f));
        graphics.fillRect (icon.withLeft (icon.getRight() - 3.5f));
    }
    graphics.setFont (font (14.0f));
    graphics.drawText (getButtonText(), getLocalBounds().withTrimmedLeft (38), juce::Justification::centredLeft, false);
}

StemForgeView::StemRow::StemRow (const std::size_t index, std::function<void (StemMixState)> onChange)
{
    const auto stem = displayName (index);
    name.setText (stem, juce::dontSendNotification);
    name.setFont (font (18.0f, Weight::bold));
    name.setBorderSize ({});
    addAndMakeVisible (name);

    mute.setTooltip ("Mute " + stem.toLowerCase());
    solo.setTooltip ("Solo " + stem.toLowerCase());
    gain.setTitle (stem + " gain");
    gain.setSliderStyle (juce::Slider::LinearHorizontal);
    gain.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 24);
    gain.setRange (-60.0, 6.0, 0.1);
    gain.setSkewFactorFromMidPoint (-12.0);
    gain.setTextValueSuffix (" dB");
    gain.setDoubleClickReturnValue (true, 0.0);
    gain.setWantsKeyboardFocus (true);
    gain.setMouseClickGrabsKeyboardFocus (false);

    const auto change = [this, callback = std::move (onChange)]
    {
        StemMixState mix;
        mix.gain = juce::Decibels::decibelsToGain (static_cast<float> (gain.getValue()), -60.0f);
        mix.muted = mute.getToggleState();
        mix.solo = solo.getToggleState();
        callback (mix);
    };
    gain.onValueChange = change;
    mute.onClick = change;
    solo.onClick = change;
    for (auto* control : { static_cast<juce::Component*> (&mute), static_cast<juce::Component*> (&solo), static_cast<juce::Component*> (&gain) })
    {
        control->setHasFocusOutline (true);
        addAndMakeVisible (control);
    }
    setInterceptsMouseClicks (false, true);
}

void StemForgeView::StemRow::setMix (const StemMixState& mix)
{
    gain.setValue (juce::Decibels::gainToDecibels (mix.gain, -60.0f), juce::dontSendNotification);
    mute.setToggleState (mix.muted, juce::dontSendNotification);
    solo.setToggleState (mix.solo, juce::dontSendNotification);
}

void StemForgeView::StemRow::setDimness (const float amount, const juce::Colour band)
{
    setColour (StemForgeLookAndFeel::foregroundColourId, palette::ink.interpolatedWith (palette::mist, amount));
    setColour (StemForgeLookAndFeel::surfaceColourId, band);
}

void StemForgeView::StemRow::resized()
{
    const auto centred = [this] (const int x, const int width, const int height)
    {
        return juce::Rectangle<int> (x, (getHeight() - height) / 2, width, height);
    };
    name.setBounds (centred (margin, 72, 28));
    mute.setBounds (centred (98, 26, 26));
    solo.setBounds (centred (130, 26, 26));
    gain.setBounds (centred (166, getWidth() - 166 - 12, 30));
}

StemForgeView::StemForgeView()
{
    setOpaque (true);
    addAndMakeVisible (bands);
    bands.onSeek = [this] (const double fraction)
    {
        const auto seconds = fraction * state.duration;
        if (onSeek != nullptr)
            onSeek (seconds);
        setPosition (seconds);
    };

    positionSlider.setTitle ("Position");
    positionSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    positionSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    positionSlider.setScrollWheelEnabled (false);
    positionSlider.setWantsKeyboardFocus (true);
    positionSlider.setMouseClickGrabsKeyboardFocus (false);
    positionSlider.textFromValueFunction = formatTime;
    positionSlider.onValueChange = [this]
    {
        const auto seconds = positionSlider.getValue();
        if (onSeek != nullptr)
            onSeek (seconds);
        setPosition (seconds);
    };
    addChildComponent (positionSlider);

    styleLabel (wordmark, 20.0f, Weight::bold, palette::mist);
    styleLabel (sourceLabel, 18.0f, Weight::bold, palette::mist);
    styleLabel (statusLabel, 14.0f, Weight::medium, palette::haze);
    styleLabel (timeLabel, 13.0f, Weight::medium, palette::mist);
    styleLabel (headline, 34.0f, Weight::bold, palette::ink);
    styleLabel (percentLabel, 34.0f, Weight::medium, palette::ink);
    styleLabel (formatsLabel, 16.0f, Weight::medium, palette::ink);
    sourceLabel.setInterceptsMouseClicks (true, false);
    statusLabel.setInterceptsMouseClicks (true, false);
    for (auto* label : std::initializer_list<juce::Label*> { &wordmark, &sourceLabel, &statusLabel, &timeLabel, &headline, &percentLabel, &formatsLabel })
        addChildComponent (label);
    wordmark.setVisible (true);
    statusLabel.setVisible (true);

    for (std::size_t index = 0; index < stemCount; ++index)
    {
        rows[index] = std::make_unique<StemRow> (index, [this, index] (const StemMixState mix)
        {
            state.mix[index] = mix;
            if (onMixChanged != nullptr)
                onMixChanged (index, mix);
            update();
        });
        addChildComponent (*rows[index]);
    }

    const auto connect = [this] (juce::Button& button, std::function<void()>& callback)
    {
        button.onClick = [&callback] { if (callback != nullptr) callback(); };
        button.setHasFocusOutline (true);
        addChildComponent (button);
    };
    connect (chooseButton, onChooseFile);
    connect (cancelButton, onCancel);
    connect (deleteButton, onDeleteCache);
    connect (reprocessButton, onReprocess);
    connect (exportButton, onExport);
    connect (playButton, onPlay);
    // It pauses too.
    playButton.onClick = [this]
    {
        const auto& callback = state.playing ? onPause : onPlay;
        if (callback != nullptr)
            callback();
    };

    for (auto* button : { &chooseButton, &cancelButton })
    {
        button->setColour (juce::TextButton::buttonOnColourId, palette::ink);
        button->setColour (juce::TextButton::textColourOnId, palette::mist);
    }
    setButtonStyle (cancelButton, ButtonStyle::filled);
    setButtonStyle (deleteButton, ButtonStyle::quiet);
    update();
}

StemForgeView::Mode StemForgeView::mode() const
{
    return state.separating ? Mode::busy
         : dragging         ? Mode::dropping
         : state.hasStems   ? Mode::loaded
                            : Mode::empty;
}

void StemForgeView::setState (const ViewState& newState)
{
    state = newState;
    update();
}

// Frames cost time, so ask for them only while something moves.
void StemForgeView::requestFrames()
{
    const auto moving = bands.isAnimating() || (state.playing && mode() == Mode::loaded);
    if (moving && frames.isEmpty())
    {
        lastFrame.reset();
        frames = { this, [this] (const double now)
        {
            const auto elapsed = now - lastFrame.value_or (now);
            lastFrame = now;
            advance (elapsed);
        } };
    }
    else if (! moving && ! frames.isEmpty())
    {
        frames = {};
    }
}

void StemForgeView::advance (const double seconds)
{
    const auto animating = bands.isAnimating();
    bands.advance (seconds);
    if (animating)
        applyAnimation();
    if (state.playing && getPosition != nullptr)
        setPosition (getPosition());
}

void StemForgeView::applyAnimation()
{
    const auto shown = bands.forged();
    for (std::size_t index = 0; index < stemCount; ++index)
    {
        rows[index]->setDimness (bands.dimness (index), bands.bandColour (index));
        rows[index]->setAlpha (shown);
    }
    // The color still covers the ruler at first.
    positionSlider.setAlpha (juce::jlimit (0.0f, 1.0f, (shown - 0.7f) / 0.3f));
}

void StemForgeView::setPosition (const double seconds)
{
    state.position = seconds;
    const auto moved = bands.setPosition (state.duration > 0.0 ? seconds / state.duration : 0.0);
    if ((moved || ! state.playing) && ! positionSlider.isMouseButtonDown())
        positionSlider.setValue (seconds, juce::dontSendNotification);
    timeLabel.setText (formatTime (seconds) + " / " + formatTime (state.duration), juce::dontSendNotification);
}

// Applies the state to every control. Cheap when nothing changed.
void StemForgeView::update()
{
    const auto now = mode();
    const auto busy = now == Mode::busy;
    const auto loaded = now == Mode::loaded;

    setTextWithTooltip (sourceLabel, state.sourceName);
    setTextWithTooltip (statusLabel, state.status);
    statusLabel.setColour (juce::Label::textColourId, state.statusIsError ? palette::error : palette::haze);
    headline.setText (busy ? state.sourceName
                           : now == Mode::dropping ? "Drop to split this song" : "Drop a song to split it into stems",
                      juce::dontSendNotification);
    percentLabel.setText (juce::String (juce::roundToInt (state.progress * 100.0)) + "%", juce::dontSendNotification);
    playButton.setButtonText (state.playing ? "Pause" : "Play");

    bands.setMix (state.mix);
    bands.setPeaks (state.peaks);
    bands.setShape (loaded ? StemBands::Shape::bands : StemBands::Shape::ingot);
    if (busy)
        jobSeen = true;
    else if (std::exchange (jobSeen, false) && loaded && state.progress >= 1.0)
        bands.forge();
    bands.setBright (now == Mode::dropping);
    bands.setProgress (busy ? std::optional (state.progress) : std::nullopt);
    for (std::size_t index = 0; index < stemCount; ++index)
        rows[index]->setMix (state.mix[index]);
    positionSlider.setRange (0.0, juce::jmax (1.0, state.duration));
    setPosition (state.position);

    sourceLabel.setVisible (! busy && state.sourceName.isNotEmpty());
    headline.setVisible (! loaded);
    percentLabel.setVisible (busy);
    formatsLabel.setVisible (now == Mode::empty);
    chooseButton.setVisible (now == Mode::empty || (! busy && state.hasStems));
    cancelButton.setVisible (busy);
    positionSlider.setVisible (loaded);
    for (auto& row : rows)
        row->setVisible (loaded);
    playButton.setVisible (state.hasStems);
    timeLabel.setVisible (state.hasStems);
    exportButton.setVisible (state.hasStems);
    deleteButton.setVisible (state.hasStems && ! state.separating);
    reprocessButton.setVisible (state.canReprocess && ! state.separating);
    setButtonStyle (chooseButton, now == Mode::empty ? ButtonStyle::filled : ButtonStyle::outline);
    setButtonStyle (exportButton, busy ? ButtonStyle::outline : ButtonStyle::filled);
    resized();
    applyAnimation();
    requestFrames();
}

void StemForgeView::paint (juce::Graphics& graphics)
{
    graphics.fillAll (mode() == Mode::dropping ? palette::raised : palette::ground);
}

void StemForgeView::resized()
{
    auto area = getLocalBounds();
    const auto header = area.removeFromTop (headerHeight);
    const auto withoutFooter = area.withTrimmedBottom (footerHeight);
    const auto ingot = hasFooter() ? withoutFooter : area;
    const auto controlWidth = controlWidthFor (getWidth());
    auto block = withoutFooter;
    const auto ruler = block.removeFromTop (rulerHeight).withTrimmedLeft (controlWidth);

    bands.setBounds (getLocalBounds());
    bands.setGeometry ({ ingot, block, controlWidth });
    // Wider than the waveforms by its thumb, so its ends line up with theirs.
    positionSlider.setBounds (ruler.expanded (6, 0));

    for (std::size_t index = 0; index < stemCount; ++index)
    {
        const auto edge = [&] (const std::size_t at) { return block.getY() + juce::roundToInt (static_cast<float> (block.getHeight()) * static_cast<float> (at) / static_cast<float> (stemCount)); };
        rows[index]->setBounds (0, edge (index), controlWidth, edge (index + 1) - edge (index));
    }
    layOutFooter (getLocalBounds().removeFromBottom (footerHeight).reduced (margin, (footerHeight - buttonHeight) / 2));
    layOutHeader (header.reduced (margin, 0));
    if (mode() != Mode::loaded)
        layOutIngot (ingot.reduced (margin, 0));
}

void StemForgeView::layOutHeader (juce::Rectangle<int> area)
{
    wordmark.setBounds (area.removeFromLeft (controlWidthFor (getWidth()) - margin));
    if (mode() == Mode::busy)
        return;
    if (mode() != Mode::empty)
    {
        const auto width = chooseButton.getBestWidthForHeight (buttonHeight);
        chooseButton.setBounds (area.removeFromRight (width).withSizeKeepingCentre (width, buttonHeight));
        area.removeFromRight (margin);
    }

    statusLabel.setFont (font (14.0f));
    statusLabel.setSplit ({});
    if (! sourceLabel.isVisible())
    {
        statusLabel.setBounds (area.withSizeKeepingCentre (area.getWidth(), 36));
        return;
    }
    const auto tall = juce::GlyphArrangement::getStringWidthInt (font (14.0f), state.status) > area.getWidth();
    area = area.withSizeKeepingCentre (area.getWidth(), tall ? 58 : 42);
    sourceLabel.setBounds (area.removeFromTop (22));
    statusLabel.setBounds (area);
}

void StemForgeView::layOutFooter (juce::Rectangle<int> area)
{
    playButton.setBounds (area.removeFromLeft (92));
    area.removeFromLeft (16);
    timeLabel.setBounds (area.withWidth (110));
    for (auto* button : { &exportButton, &reprocessButton, &deleteButton })
    {
        if (! button->isVisible())
            continue;
        button->setBounds (area.removeFromRight (button->getBestWidthForHeight (buttonHeight)));
        area.removeFromRight (8);
    }
}

void StemForgeView::layOutIngot (juce::Rectangle<int> area)
{
    struct Line { juce::Component* component; int height, gapAbove, width; };
    juce::Array<Line> lines { { &headline, 46, 0, area.getWidth() } };
    const auto button = [this] (juce::TextButton& b, const int gap) { return Line { &b, 40, gap, b.getBestWidthForHeight (40) }; };
    if (mode() == Mode::empty)
    {
        lines.add ({ &formatsLabel, 24, 2, area.getWidth() });
        lines.add (button (chooseButton, 24));
    }
    else if (mode() == Mode::busy)
    {
        lines.add ({ &percentLabel, 46, 12, area.getWidth() });
        lines.add ({ &statusLabel, 24, 2, area.getWidth() });
        lines.add (button (cancelButton, 24));
        statusLabel.setFont (font (16.0f));
    }

    auto height = 0;
    for (const auto& line : lines)
        height += line.gapAbove + line.height;
    area = area.withSizeKeepingCentre (area.getWidth(), height);
    for (const auto& line : lines)
    {
        area.removeFromTop (line.gapAbove);
        line.component->setBounds (area.removeFromTop (line.height).withWidth (line.width));
    }

    headline.setSplit ({});
    if (mode() == Mode::busy)
        for (auto* label : { &headline, &percentLabel, &statusLabel })
            label->setSplit (static_cast<float> (state.progress * getWidth() - label->getX()));
}

void StemForgeView::setDragging (const bool isDragging)
{
    dragging = isDragging;
    update();
    repaint();
}

bool StemForgeView::isInterestedInFileDrag (const juce::StringArray& files)
{
    return ! state.separating && files.size() == 1 && isSupportedAudioFile (juce::File (files[0]));
}

void StemForgeView::fileDragEnter (const juce::StringArray&, int, int) { setDragging (true); }
void StemForgeView::fileDragExit (const juce::StringArray&)            { setDragging (false); }

void StemForgeView::filesDropped (const juce::StringArray& files, int, int)
{
    setDragging (false);
    if (files.size() == 1 && onDrop != nullptr)
        onDrop (juce::File (files[0]));
}
}
