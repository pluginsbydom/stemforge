#pragma once

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <JuceHeader.h>
#include "LookAndFeel.h"
#include "StemBands.h"

namespace stemforge
{
struct ViewState
{
    juce::String sourceName;
    juce::String status;
    bool statusIsError = false;
    bool separating = false;
    bool hasStems = false;
    bool canReprocess = false;
    bool playing = false;
    double progress = 0.0;
    double position = 0.0;
    double duration = 0.0;
    std::array<StemMixState, stemCount> mix;
    std::shared_ptr<const StemPeaks> peaks;
};

// The whole window. It knows nothing about the processor.
class StemForgeView final : public juce::Component,
                            public juce::FileDragAndDropTarget
{
public:
    StemForgeView();

    std::function<void()> onChooseFile, onPlay, onPause, onExport, onReprocess, onCancel, onDeleteCache;
    std::function<void (const juce::File&)> onDrop;
    std::function<void (double seconds)> onSeek;
    std::function<void (std::size_t index, StemMixState)> onMixChanged;
    // Asked on every frame while the song plays.
    std::function<double()> getPosition;

    void setState (const ViewState&);
    void advance (double seconds);

    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray& files, int x, int y) override;
    void fileDragExit (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

private:
    // A label that changes color where the progress edge crosses it.
    class SplitLabel final : public juce::Label
    {
    public:
        void setSplit (std::optional<float> x);
        void paint (juce::Graphics&) override;

    private:
        std::optional<float> split;
    };

    class PlayButton final : public juce::TextButton
    {
    public:
        using juce::TextButton::TextButton;
        void paintButton (juce::Graphics&, bool isOver, bool isDown) override;
    };

    // One stem's controls. The color of its band shows through from behind.
    struct StemRow final : juce::Component
    {
        StemRow (std::size_t index, std::function<void (StemMixState)> onChange);
        void setMix (const StemMixState&);
        void setDimness (float amount, juce::Colour band);
        void resized() override;
        void colourChanged() override { repaint(); }

        juce::Label name;
        juce::ToggleButton mute { "M" }, solo { "S" };
        juce::Slider gain;
    };

    enum class Mode { empty, dropping, busy, loaded };

    [[nodiscard]] Mode mode() const;
    [[nodiscard]] bool hasFooter() const { return state.hasStems || (state.canReprocess && ! state.separating); }
    void update();
    void setPosition (double seconds);
    void setDragging (bool);
    void applyAnimation();
    void requestFrames();
    void layOutHeader (juce::Rectangle<int>);
    void layOutFooter (juce::Rectangle<int>);
    void layOutIngot (juce::Rectangle<int>);

    ViewState state;
    bool dragging = false;
    bool jobSeen = false;

    StemBands bands;
    juce::Slider positionSlider;
    juce::Label wordmark { {}, "StemForge" };
    juce::Label sourceLabel, timeLabel;
    SplitLabel statusLabel, headline, percentLabel;
    juce::Label formatsLabel { {}, "WAV, FLAC or MP3" };
    juce::TextButton chooseButton { "Choose file" }, cancelButton { "Cancel" };
    PlayButton playButton { "Play" };
    juce::TextButton deleteButton { "Delete cache" }, reprocessButton { "Reprocess" }, exportButton { "Export WAVs" };
    std::array<std::unique_ptr<StemRow>, stemCount> rows;
    juce::TooltipWindow tooltips { this, 600 };
    juce::VBlankAttachment frames;
    std::optional<double> lastFrame;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StemForgeView)
};
}
