#include "LookAndFeel.h"

#if JUCE_WINDOWS
 #define WIN32_LEAN_AND_MEAN
 #define NOMINMAX
 #include <windows.h>
#elif JUCE_MAC
 #include <objc/message.h>
 #include <objc/runtime.h>
#endif

namespace stemforge
{
namespace
{
constexpr float cornerSize = 4.0f;
constexpr int buttonPadding = 16;
constexpr int alertMargin = 24;
const juce::Identifier buttonStyleId { "stemForgeButtonStyle" };

ButtonStyle styleOf (const juce::Button& button)
{
    return static_cast<ButtonStyle> (static_cast<int> (button.getProperties().getWithDefault (buttonStyleId, 0)));
}

juce::TextLayout tooltipLayout (const juce::String& text)
{
    juce::AttributedString string;
    string.append (text, font (13.0f), palette::mist);
    juce::TextLayout layout;
    layout.createLayout (string, 420.0f);
    return layout;
}

juce::String rulerText (const int seconds)
{
    return juce::String (seconds / 60) + ":" + juce::String (seconds % 60).paddedLeft ('0', 2);
}

// Outlives the editor, so a message that is still open keeps its look when the editor closes.
class Alert final : public juce::AlertWindow
{
public:
    Alert (const juce::String& title, const juce::String& message, juce::MessageBoxIconType icon, juce::Component* associated)
        : AlertWindow (title, message, icon, associated)
    {
        setLookAndFeel (&*look);
    }

    ~Alert() override { setLookAndFeel (nullptr); }

private:
    juce::SharedResourcePointer<StemForgeLookAndFeel> look;
};
}

Typefaces::Typefaces()
    : medium (juce::Typeface::createSystemTypefaceFor (BinaryData::FamiljenGrotesk500_ttf, BinaryData::FamiljenGrotesk500_ttfSize)),
      bold (juce::Typeface::createSystemTypefaceFor (BinaryData::FamiljenGrotesk700_ttf, BinaryData::FamiljenGrotesk700_ttfSize))
{
}

juce::Font font (const float size, const Weight weight)
{
    const juce::SharedResourcePointer<Typefaces> typefaces;
    return juce::FontOptions (weight == Weight::bold ? typefaces->bold : typefaces->medium).withPointHeight (size);
}

void setButtonStyle (juce::Button& button, const ButtonStyle style)
{
    if (button.getProperties().set (buttonStyleId, static_cast<int> (style)))
        button.repaint();
}

bool animationsEnabled()
{
#if JUCE_WINDOWS
    BOOL enabled = TRUE;
    SystemParametersInfoW (SPI_GETCLIENTAREAANIMATION, 0, &enabled, 0);
    return enabled != FALSE;
#elif JUCE_MAC
    const auto workspace = reinterpret_cast<id (*) (Class, SEL)> (objc_msgSend) (
        objc_getClass ("NSWorkspace"), sel_registerName ("sharedWorkspace"));
    const auto reduced = reinterpret_cast<BOOL (*) (id, SEL)> (objc_msgSend) (
        workspace, sel_registerName ("accessibilityDisplayShouldReduceMotion"));
    return ! reduced;
#else
    return true;
#endif
}

StemForgeLookAndFeel::StemForgeLookAndFeel()
{
    setColour (foregroundColourId, palette::mist);
    setColour (surfaceColourId, palette::ground);
    setColour (juce::Label::textColourId, palette::mist);
    setColour (juce::TextButton::buttonOnColourId, palette::bands[0]);
    setColour (juce::TextButton::textColourOnId, palette::ink);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::backgroundColourId, palette::ground);
    setColour (juce::TextEditor::textColourId, palette::mist);
    setColour (juce::TextEditor::highlightColourId, palette::outline);
    setColour (juce::TextEditor::highlightedTextColourId, palette::mist);
    setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    setColour (juce::TextEditor::focusedOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::CaretComponent::caretColourId, palette::mist);
    setColour (juce::AlertWindow::backgroundColourId, palette::raised);
    setColour (juce::AlertWindow::textColourId, palette::mist);
    setColour (juce::ResizableWindow::backgroundColourId, palette::ground);
}

juce::Colour StemForgeLookAndFeel::buttonTextColour (const juce::Button& button)
{
    switch (styleOf (button))
    {
        case ButtonStyle::filled:  return button.findColour (juce::TextButton::textColourOnId);
        case ButtonStyle::quiet:   return button.isOver() ? palette::mist : palette::haze;
        case ButtonStyle::outline: break;
    }
    return button.findColour (foregroundColourId, true);
}

void StemForgeLookAndFeel::drawButtonBackground (juce::Graphics& graphics, juce::Button& button, const juce::Colour&,
                                                 const bool isOver, const bool isDown)
{
    const auto style = styleOf (button);
    const auto bounds = button.getLocalBounds().toFloat();
    if (style == ButtonStyle::filled)
    {
        const auto fill = button.findColour (juce::TextButton::buttonOnColourId);
        graphics.setColour (isDown ? fill.interpolatedWith (palette::ground, 0.18f)
                                   : isOver ? fill.interpolatedWith (juce::Colours::white, 0.18f) : fill);
        graphics.fillRoundedRectangle (bounds, cornerSize);
        return;
    }
    if (style == ButtonStyle::quiet)
        return;

    if (isOver || isDown)
    {
        graphics.setColour (palette::raised);
        graphics.fillRoundedRectangle (bounds, cornerSize);
    }
    graphics.setColour (palette::outline);
    graphics.drawRoundedRectangle (bounds.reduced (0.5f), cornerSize, 1.0f);
}

void StemForgeLookAndFeel::drawButtonText (juce::Graphics& graphics, juce::TextButton& button, bool, bool)
{
    graphics.setColour (buttonTextColour (button));
    graphics.setFont (getTextButtonFont (button, button.getHeight()));
    graphics.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, false);
}

juce::Font StemForgeLookAndFeel::getTextButtonFont (juce::TextButton& button, int)
{
    return font (14.0f, styleOf (button) == ButtonStyle::filled ? Weight::bold : Weight::medium);
}

int StemForgeLookAndFeel::getTextButtonWidthToFitText (juce::TextButton& button, const int height)
{
    return 2 * buttonPadding
         + juce::GlyphArrangement::getStringWidthInt (getTextButtonFont (button, height), button.getButtonText());
}

void StemForgeLookAndFeel::drawToggleButton (juce::Graphics& graphics, juce::ToggleButton& button, const bool isOver, bool)
{
    const auto foreground = button.findColour (foregroundColourId, true);
    const auto surface = button.findColour (surfaceColourId, true);
    const auto bounds = button.getLocalBounds().toFloat();
    const auto on = button.getToggleState();

    if (on || isOver)
    {
        graphics.setColour (on ? foreground : foreground.withMultipliedAlpha (0.14f));
        graphics.fillRoundedRectangle (bounds, cornerSize);
    }
    if (! on)
    {
        graphics.setColour (foreground);
        graphics.drawRoundedRectangle (bounds.reduced (0.6f), cornerSize, 1.2f);
    }
    graphics.setColour (on ? surface : foreground);
    graphics.setFont (font (13.0f, Weight::bold));
    graphics.drawText (button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, false);
}

void StemForgeLookAndFeel::drawLinearSlider (juce::Graphics& graphics, const int x, const int y, const int width,
                                             const int height, const float position, float, float,
                                             juce::Slider::SliderStyle, juce::Slider& slider)
{
    const auto area = juce::Rectangle<int> (x, y, width, height).toFloat();
    // The only slider without a readout is the song position, which is the time ruler.
    if (slider.getTextBoxPosition() == juce::Slider::NoTextBox)
    {
        drawRuler (graphics, area, position, slider);
        return;
    }

    const auto foreground = slider.findColour (foregroundColourId, true);
    const auto centre = area.getCentreY();
    graphics.setColour (foreground);
    graphics.fillRect (area.getX(), centre - 1.0f, area.getWidth(), 2.0f);
    graphics.fillRect (slider.getPositionOfValue (0.0) - 0.75f, centre - 8.0f, 1.5f, 16.0f);

    juce::Path thumb;
    thumb.startNewSubPath (position, centre - 11.0f);
    thumb.lineTo (position + 6.0f, centre);
    thumb.lineTo (position, centre + 11.0f);
    thumb.lineTo (position - 6.0f, centre);
    thumb.closeSubPath();
    // The gap keeps the thumb readable while it sits on the 0 dB tick.
    graphics.setColour (slider.findColour (surfaceColourId, true));
    graphics.strokePath (thumb, juce::PathStrokeType (2.5f));
    graphics.setColour (foreground);
    graphics.fillPath (thumb);
}

void StemForgeLookAndFeel::drawRuler (juce::Graphics& graphics, const juce::Rectangle<float> area, const float exactPosition,
                                      juce::Slider& slider)
{
    const auto seconds = slider.getMaximum();
    const auto pixelsPerSecond = area.getWidth() / static_cast<float> (seconds);
    constexpr std::array steps { 1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1800, 3600 };
    const auto step = std::find_if (steps.begin(), steps.end() - 1,
                                     [=] (const int candidate) { return static_cast<float> (candidate) * pixelsPerSecond >= 64.0f; });

    graphics.setFont (font (13.0f));
    for (int second = 0; second <= static_cast<int> (seconds); second += *step)
    {
        const auto tick = area.getX() + static_cast<float> (second) * pixelsPerSecond;
        graphics.setColour (palette::outline);
        graphics.fillRect (tick, area.getBottom() - 7.0f, 1.0f, 7.0f);
        const juce::Rectangle<float> text (tick + 8.0f, area.getY(), 44.0f, area.getHeight() - 3.0f);
        if (text.getRight() > area.getRight())
            break;
        graphics.setColour (palette::haze);
        graphics.drawText (rulerText (second), text, juce::Justification::centredLeft, false);
    }

    // Rounded like the playhead below it, so the two meet.
    const auto position = area.getX() + 0.5f * std::round (2.0f * (exactPosition - area.getX()));
    juce::Path handle;
    handle.startNewSubPath (position - 5.0f, area.getBottom() - 15.0f);
    handle.lineTo (position + 5.0f, area.getBottom() - 15.0f);
    handle.lineTo (position + 5.0f, area.getBottom() - 6.0f);
    handle.lineTo (position, area.getBottom());
    handle.lineTo (position - 5.0f, area.getBottom() - 6.0f);
    handle.closeSubPath();
    graphics.setColour (palette::ground);
    graphics.strokePath (handle, juce::PathStrokeType (4.0f));
    graphics.setColour (palette::mist);
    graphics.fillPath (handle);
}

juce::Label* StemForgeLookAndFeel::createSliderTextBox (juce::Slider& slider)
{
    auto* label = LookAndFeel_V4::createSliderTextBox (slider);
    label->removeColour (juce::Label::textColourId);
    label->setColour (juce::TextEditor::textColourId, palette::mist);
    label->setColour (juce::TextEditor::backgroundColourId, palette::ground);
    label->setColour (juce::TextEditor::highlightColourId, palette::outline);
    label->setJustificationType (juce::Justification::centredRight);
    label->setMinimumHorizontalScale (1.0f);
    return label;
}

void StemForgeLookAndFeel::drawLabelText (juce::Graphics& graphics, juce::Label& label, const juce::Colour colour)
{
    auto& look = label.getLookAndFeel();
    const auto textFont = look.getLabelFont (label);
    const auto area = look.getLabelBorderSize (label).subtractedFrom (label.getLocalBounds());
    graphics.setColour (colour);
    graphics.setFont (textFont);
    graphics.drawFittedText (label.getText(), area, label.getJustificationType(),
                             juce::jmax (1, static_cast<int> (static_cast<float> (area.getHeight()) / textFont.getHeight())),
                             1.0f);
}

void StemForgeLookAndFeel::drawLabel (juce::Graphics& graphics, juce::Label& label)
{
    if (! label.isBeingEdited())
        drawLabelText (graphics, label, label.isColourSpecified (juce::Label::textColourId)
                                            ? label.findColour (juce::Label::textColourId)
                                            : label.findColour (foregroundColourId, true));
}

juce::Font StemForgeLookAndFeel::getLabelFont (juce::Label& label)
{
    return dynamic_cast<juce::Slider*> (label.getParentComponent()) != nullptr ? font (13.0f) : label.getFont();
}

juce::Rectangle<int> StemForgeLookAndFeel::getTooltipBounds (const juce::String& text, const juce::Point<int> position,
                                                             const juce::Rectangle<int> area)
{
    const auto layout = tooltipLayout (text);
    const auto width = juce::roundToInt (layout.getWidth()) + 21;
    const auto height = juce::roundToInt (layout.getHeight()) + 14;
    return juce::Rectangle<int> (position.x > area.getCentreX() ? position.x - width - 8 : position.x + 16,
                                 position.y > area.getCentreY() ? position.y - height - 6 : position.y + 20, width, height)
        .constrainedWithin (area);
}

void StemForgeLookAndFeel::drawTooltip (juce::Graphics& graphics, const juce::String& text, const int width, const int height)
{
    const auto bounds = juce::Rectangle<int> (width, height).toFloat();
    graphics.fillAll (palette::ground);
    graphics.setColour (palette::outline);
    graphics.drawRect (bounds, 1.0f);
    tooltipLayout (text).draw (graphics, bounds.reduced (10.0f, 7.0f));
}

juce::AlertWindow* StemForgeLookAndFeel::createAlertWindow (const juce::String& title, const juce::String& message,
                                                            const juce::String& button1, const juce::String& button2,
                                                            const juce::String& button3, const juce::MessageBoxIconType icon,
                                                            const int numButtons, juce::Component* associated)
{
    using Key = juce::KeyPress;
    // With no icon type JUCE centers the text.
    auto* alert = new Alert (title, message, icon == juce::MessageBoxIconType::NoIcon ? juce::MessageBoxIconType::InfoIcon : icon,
                             associated);
    if (numButtons == 1)
        alert->addButton (button1, 0, Key (Key::escapeKey), Key (Key::returnKey));
    else
        alert->addButton (button1, 1, Key (Key::returnKey));
    if (numButtons == 3)
        alert->addButton (button2, 2);
    if (numButtons > 1)
        alert->addButton (numButtons == 3 ? button3 : button2, 0, Key (Key::escapeKey));

    alert->centreAroundComponent (associated, alert->getWidth(), alert->getHeight() + 12);
    auto right = alert->getWidth() - alertMargin;
    for (int index = alert->getNumButtons(); --index >= 0;)
    {
        auto* button = alert->getButton (index);
        button->setTopRightPosition (right, alert->getHeight() - alertMargin - button->getHeight());
        button->setHasFocusOutline (true);
        right -= button->getWidth() + 8;
    }
    setButtonStyle (*alert->getButton (0), ButtonStyle::filled);
    return alert;
}

void StemForgeLookAndFeel::drawAlertBox (juce::Graphics& graphics, juce::AlertWindow& alert, const juce::Rectangle<int>&,
                                         juce::TextLayout& text)
{
    graphics.fillAll (palette::raised);
    graphics.setColour (palette::outline);
    graphics.drawRect (alert.getLocalBounds());
    text.draw (graphics, alert.getLocalBounds().reduced (alertMargin).toFloat());
}

std::unique_ptr<juce::FocusOutline> StemForgeLookAndFeel::createFocusOutlineForComponent (juce::Component& component)
{
    // A click focuses a button too, and needs no outline.
    if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown())
        return nullptr;

    struct Outline final : juce::FocusOutline::OutlineWindowProperties
    {
        explicit Outline (const juce::Colour c) : colour (c) {}

        juce::Rectangle<int> getOutlineBounds (juce::Component& target) override
        {
            return target.getScreenBounds().expanded (4);
        }

        void drawOutline (juce::Graphics& graphics, const int width, const int height) override
        {
            graphics.setColour (colour);
            graphics.drawRoundedRectangle (juce::Rectangle<int> (width, height).toFloat().reduced (1.0f), cornerSize + 3.0f, 2.0f);
        }

        juce::Colour colour;
    };
    return std::make_unique<juce::FocusOutline> (
        std::make_unique<Outline> (component.findColour (foregroundColourId, true)));
}

void StemForgeLookAndFeel::drawCornerResizer (juce::Graphics& graphics, const int width, const int height, bool, bool)
{
    graphics.setColour (palette::haze.withAlpha (0.6f));
    for (const auto inset : { 5, 9 })
        graphics.drawLine (static_cast<float> (width - inset), static_cast<float> (height - 2),
                           static_cast<float> (width - 2), static_cast<float> (height - inset), 1.2f);
}
}
