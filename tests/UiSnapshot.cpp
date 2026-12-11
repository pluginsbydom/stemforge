// Draws the window in each of its states to PNG files. Nothing here is the user's: the song is made up.
#include <JuceHeader.h>
#include <iostream>
#include "../src/StemForgeView.h"

namespace
{
using namespace stemforge;

std::shared_ptr<const StemPeaks> inventPeaks()
{
    auto peaks = std::make_shared<StemPeaks>();
    juce::Random random (7);
    constexpr float tau = juce::MathConstants<float>::twoPi;
    for (std::size_t stem = 0; stem < stemCount; ++stem)
    {
        for (int column = 0; column < peakColumns; ++column)
        {
            const auto t = static_cast<float> (column) / static_cast<float> (peakColumns);
            const auto beat = std::fmod (t * 128.0f, 1.0f);
            const auto rough = 0.75f + 0.25f * random.nextFloat();
            const auto phrase = std::max (0.0f, std::sin (t * tau * 7.0f)) * (t > 0.08f && t < 0.94f ? 1.0f : 0.0f);
            const std::array<float, stemCount> level {
                0.75f * phrase * (0.5f + 0.5f * std::abs (std::sin (t * tau * 61.0f))),
                (t < 0.06f ? 0.0f : 1.0f) * (0.95f * std::exp (-7.0f * beat) + 0.1f),
                (t < 0.12f ? 0.0f : 0.55f) * (0.7f + 0.3f * std::exp (-2.0f * std::fmod (t * 64.0f, 1.0f))),
                0.35f * (0.4f + 0.6f * std::exp (-3.0f * std::fmod (t * 32.0f, 1.0f))) * (t > 0.45f ? 1.0f : 0.5f),
                (std::fmod (t, 0.25f) < 0.17f ? 0.28f : 0.02f) * std::exp (-1.5f * std::fmod (t * 48.0f, 1.0f)),
                0.14f * (0.6f + 0.4f * std::sin (t * tau * 3.0f))
            };
            (*peaks)[stem].push_back (level[stem] * rough);
        }
    }
    return peaks;
}

struct Snapshots
{
    juce::File folder;
    StemForgeView& view;

    bool save (const juce::String& name)
    {
        for (const auto scale : { 1.0f, 1.5f })
        {
            const auto image = view.createComponentSnapshot (view.getLocalBounds(), true, scale);
            const auto file = folder.getChildFile (name + (scale > 1.0f ? "@1.5x.png" : ".png"));
            file.deleteFile();
            juce::FileOutputStream stream (file);
            if (! stream.openedOk() || ! juce::PNGImageFormat().writeImageToStream (image, stream))
                return false;
        }
        return true;
    }
};
}

int main (int argumentCount, char** arguments)
{
    if (argumentCount != 2)
    {
        std::cerr << "Pass the folder to write to.\n";
        return 2;
    }
    const juce::ScopedJuceInitialiser_GUI juceRuntime;
    const juce::SharedResourcePointer<StemForgeLookAndFeel> look;
    StemForgeView view;
    view.setLookAndFeel (&*look);
    view.setSize (900, 640);

    Snapshots snapshots { juce::File::getCurrentWorkingDirectory().getChildFile (juce::String::fromUTF8 (arguments[1])), view };
    if (! snapshots.folder.createDirectory())
        return 1;
    auto ok = true;

    ViewState empty;
    empty.status = "Drop a WAV, FLAC, or MP3 file to begin.";
    view.setState (empty);
    ok &= snapshots.save ("empty");

    view.fileDragEnter ({}, 0, 0);
    ok &= snapshots.save ("drag-over-empty");
    view.fileDragExit ({});

    ViewState busy;
    busy.sourceName = "Night ferry.wav";
    busy.status = juce::String::fromUTF8 ("Separating on CUDA…");
    busy.separating = true;
    busy.canReprocess = true;
    busy.progress = 0.08;
    view.setState (busy);
    ok &= snapshots.save ("busy-08");
    busy.progress = 0.4;
    view.setState (busy);
    ok &= snapshots.save ("busy-40");

    ViewState loaded;
    loaded.sourceName = busy.sourceName;
    loaded.status = "Separation complete.";
    loaded.hasStems = true;
    loaded.canReprocess = true;
    loaded.progress = 1.0;
    loaded.duration = 187.0;
    loaded.peaks = inventPeaks();
    view.setState (loaded);
    for (int frame = 1; frame <= 8; ++frame)
    {
        view.advance (0.1);
        if (frame % 2 == 1)
            ok &= snapshots.save ("forging-" + juce::String (frame * 100) + "ms");
    }
    ok &= snapshots.save ("loaded");

    auto playing = loaded;
    playing.status = "Loaded stems from cache.";
    playing.playing = true;
    playing.position = 71.0;
    playing.mix[1].gain = 0.35f;
    playing.mix[2].muted = true;
    playing.mix[4].gain = 1.9f;
    view.getPosition = [] { return 71.0; };
    view.setState (playing);
    view.advance (0.06);
    ok &= snapshots.save ("muting");
    view.advance (0.2);
    ok &= snapshots.save ("playing");

    auto solo = playing;
    solo.mix[0].solo = true;
    view.setState (solo);
    view.advance (0.2);
    ok &= snapshots.save ("solo");

    view.fileDragEnter ({}, 0, 0);
    ok &= snapshots.save ("drag-over-loaded");
    view.fileDragExit ({});

    auto reprocessing = loaded;
    reprocessing.separating = true;
    reprocessing.peaks = nullptr;
    reprocessing.progress = 0.4;
    reprocessing.status = busy.status;
    view.setState (reprocessing);
    ok &= snapshots.save ("busy-again");

    ViewState error;
    error.sourceName = busy.sourceName;
    error.canReprocess = true;
    error.statusIsError = true;
    error.status = "Cached stems are missing. Relocate the source or separate it again.";
    view.setState (error);
    ok &= snapshots.save ("error");

    auto longest = loaded;
    longest.sourceName = "The Extremely Long Band Name feat. Somebody Else - A Song Title That Goes On (Extended Remaster 2019) [24bit].flac";
    longest.statusIsError = true;
    longest.status = "The separation worker exited without a result (code 3221225477). Traceback (most recent call last): "
                     "RuntimeError: CUDA out of memory. Tried to allocate 2.20 GiB (GPU 0; 8.00 GiB total capacity; 6.11 GiB already allocated)";
    longest.duration = 6127.0;
    longest.position = 6100.0;
    for (auto& mix : longest.mix)
        mix.gain = 0.0f;
    view.setState (longest);
    ok &= snapshots.save ("longest");
    auto longestBusy = busy;
    longestBusy.sourceName = longest.sourceName;
    view.setState (longestBusy);
    ok &= snapshots.save ("longest-busy");
    auto longestEmpty = error;
    longestEmpty.sourceName = longest.sourceName;
    longestEmpty.status = longest.status;
    view.setState (longestEmpty);
    ok &= snapshots.save ("longest-error");

    for (const auto size : { juce::Point<int> (760, 560), juce::Point<int> (1400, 960) })
    {
        const auto suffix = "-" + juce::String (size.x) + "x" + juce::String (size.y);
        view.setSize (size.x, size.y);
        view.setState (empty);
        ok &= snapshots.save ("empty" + suffix);
        view.setState (longestBusy);
        ok &= snapshots.save ("busy" + suffix);
        longest.position = 2100.0;
        view.setState (size.x < 800 ? longest : solo);
        view.advance (2.0);
        ok &= snapshots.save ("loaded" + suffix);
    }

    const std::unique_ptr<juce::AlertWindow> alert (look->createAlertWindow (
        "Delete cached stems?", "This removes only the cached stems for the current song. The source audio is not changed.",
        "Delete", "Keep", {}, juce::MessageBoxIconType::WarningIcon, 2, nullptr));
    const auto image = alert->createComponentSnapshot (alert->getLocalBounds());
    juce::FileOutputStream stream (snapshots.folder.getChildFile ("alert.png"));
    stream.setPosition (0);
    stream.truncate();
    ok &= juce::PNGImageFormat().writeImageToStream (image, stream);

    view.setLookAndFeel (nullptr);
    return ok ? 0 : 1;
}
