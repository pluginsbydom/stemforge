#pragma once

#include <array>
#include <JuceHeader.h>
#include "StemTypes.h"

namespace stemforge
{
namespace palette
{
inline const juce::Colour ground { 0xff1c2136 };
inline const juce::Colour raised { 0xff2a3150 };
inline const juce::Colour outline { 0xff454f78 };
inline const juce::Colour mist   { 0xffe6e9f5 };
inline const juce::Colour haze   { 0xffa3abc9 };
inline const juce::Colour ink    { 0xff191b2b };
inline const juce::Colour error  { 0xffff9c8a };

// The colors steel passes through as it is heated, one per stem.
inline const std::array<juce::Colour, stemCount> bands {
    juce::Colour { 0xfff4dfa1 }, juce::Colour { 0xffefb65b }, juce::Colour { 0xffe58b62 },
    juce::Colour { 0xffce7f9f }, juce::Colour { 0xff9a8ed0 }, juce::Colour { 0xff7fb4da }
};

// How far a color goes into the ground when it is silent, or not reached by the progress yet.
constexpr float dimAmount = 0.7f;
}

enum class Weight { medium, bold };
juce::Font font (float size, Weight weight = Weight::medium);

enum class ButtonStyle { outline, filled, quiet };
void setButtonStyle (juce::Button&, ButtonStyle);

// False when the system is set to show no animations.
bool animationsEnabled();

struct Typefaces
{
    Typefaces();
    juce::Typeface::Ptr medium, bold;
};

class StemForgeLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    // The color of text and marks, and of the surface below them. Set on a parent, its children inherit them.
    enum ColourIds { foregroundColourId = 0x5f0001, surfaceColourId };

    StemForgeLookAndFeel();

    static void drawLabelText (juce::Graphics&, juce::Label&, juce::Colour);
    static juce::Colour buttonTextColour (const juce::Button&);

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool isOver, bool isDown) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool isOver, bool isDown) override;
    juce::Font getTextButtonFont (juce::TextButton&, int height) override;
    int getTextButtonWidthToFitText (juce::TextButton&, int height) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool isOver, bool isDown) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int width, int height, float position, float minimum,
                           float maximum, juce::Slider::SliderStyle, juce::Slider&) override;
    int getSliderThumbRadius (juce::Slider&) override { return 6; }
    juce::Label* createSliderTextBox (juce::Slider&) override;

    void drawLabel (juce::Graphics&, juce::Label&) override;
    juce::Font getLabelFont (juce::Label&) override;

    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int> area) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int width, int height) override;

    juce::AlertWindow* createAlertWindow (const juce::String& title, const juce::String& message,
                                          const juce::String& button1, const juce::String& button2,
                                          const juce::String& button3, juce::MessageBoxIconType, int numButtons,
                                          juce::Component* associated) override;
    void drawAlertBox (juce::Graphics&, juce::AlertWindow&, const juce::Rectangle<int>&, juce::TextLayout&) override;
    int getAlertWindowButtonHeight() override        { return 36; }
    juce::Font getAlertWindowTitleFont() override    { return font (18.0f, Weight::bold); }
    juce::Font getAlertWindowMessageFont() override  { return font (14.0f); }
    juce::Font getAlertWindowFont() override         { return font (14.0f); }

    std::unique_ptr<juce::FocusOutline> createFocusOutlineForComponent (juce::Component&) override;
    void drawCornerResizer (juce::Graphics&, int width, int height, bool isOver, bool isDragging) override;

private:
    void drawRuler (juce::Graphics&, juce::Rectangle<float> area, float position, juce::Slider&);

    juce::SharedResourcePointer<Typefaces> typefaces;
};
}
