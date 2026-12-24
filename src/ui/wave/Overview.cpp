#include "Overview.h"
#include "ui/support/Format.h"
#include "ui/theme/ImageCache.h"
#include "ui/theme/Theme.h"
#include <cmath>

namespace aidj::ui
{
namespace { constexpr int sectionHeight = 3; }

juce::Image drawWholeTrack (juce::Graphics& g, const analysis::Waveform& wave, int width, int height, float strength, juce::Colour behind)
{
    if (width <= 0 || height <= 0 || wave.seconds <= 0.0) return {};
    juce::Image image (juce::Image::ARGB, width, height, false, *g.getInternalContext().getPreferredImageTypeForTemporaryImages());
    BandColumns columns;
    columns.clear ((std::size_t) width);
    columns.add (wave, 0, width, 0.0, wave.seconds / width, {});

    WaveColors colors;
    colors.resize ((std::size_t) width);
    const auto shown = [&] (juce::Colour c) { return PixelCanvas::packed (behind.interpolatedWith (c, strength)); };
    colors.fill (0, width, { shown (color::waveLow), shown (color::waveMid), shown (color::waveHigh) });

    PixelCanvas canvas (image);
    canvas.halfWave (image.getBounds(), columns, colors, PixelCanvas::packed (behind));
    return image;
}

Overview::Overview (Source& s, const PlannedMoves& m, int d) : source (s), moves (m), deck (d)
{
    setOpaque (true);
    setTitle ("Overview of deck " + juce::String (d + 1));
}

double Overview::length() const
{
    if (track == nullptr) return 0.0;
    return track->analysis != nullptr ? track->analysis->seconds : track->seconds;
}

int Overview::xOf (double seconds) const        { return length() > 0.0 ? juce::roundToInt (seconds / length() * getWidth()) : 0; }

double Overview::exitSeconds() const
{
    const auto& state = source.snapshot().decks[(std::size_t) deck];
    const auto* session = moves.state();
    if (state.isTaken || track == nullptr || track->analysis == nullptr || session == nullptr || session->plan == nullptr || session->timeline == nullptr) return -1.0;
    const auto* mix = session->plan->mixOutOf ((int) state.segment);
    return mix != nullptr ? track->analysis->grid.secondsAt (mix->atBar * 4.0) : -1.0;
}

void Overview::frame()
{
    const auto& now = source.deck (deck).track;
    const auto next = now != nullptr ? source.waveform (now->id) : nullptr;

    if (now != track || next != wave)
    {
        if (next != wave || now == nullptr || track == nullptr || now->id != track->id) ahead = past = {};
        track = now;
        wave = next;
        repaint();
    }

    const int x = xOf (source.snapshot().decks[(std::size_t) deck].sourceSeconds);
    const auto exit = exitSeconds();
    if (exit != drawnExit) repaint();
    if (x == drawnX) return;
    repaint (juce::jmin (x, drawnX) - 2, 0, std::abs (x - drawnX) + 5, getHeight());
}

void Overview::paint (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.fillAll (color::deep);
    if (track == nullptr) return;

    const auto area = getLocalBounds().withTrimmedTop (sectionHeight + 1);
    const int width = grid.count ((float) area.getWidth()), height = grid.count ((float) area.getHeight());

    if (wave != nullptr && (ahead.isNull() || ahead.getWidth() != width || ahead.getHeight() != height))
    {
        ahead = drawWholeTrack (g, *wave, width, height, 1.0f, color::deep);
        past = drawWholeTrack (g, *wave, width, height, 0.35f, color::deep);
    }

    const auto& state = source.snapshot().decks[(std::size_t) deck];
    drawnX = xOf (state.sourceSeconds);
    drawnExit = exitSeconds();

    for (const auto& [image, part] : { std::pair (past, area.withWidth (drawnX)), std::pair (ahead, area.withLeft (drawnX)) })
    {
        const juce::Graphics::ScopedSaveState saved (g);
        if (image.isValid() && g.reduceClipRegion (part)) copyImage (g, grid, image, area.getTopLeft().toFloat());
    }

    if (const auto* analysis = track->analysis.get(); analysis != nullptr && analysis->grid.isValid())
    {
        for (auto& s : analysis->sections)
        {
            const int left = xOf (analysis->grid.secondsAt (s.bar * 4.0)), right = xOf (analysis->grid.secondsAt (s.end() * 4.0));
            g.setColour (color::phrase[s.energy < 5.5f && s.kind != Section::Kind::build ? 0 : s.energy < 7.5f ? 1 : 2]);
            g.fillRect (left, 0, juce::jmax (1, right - left - 1), sectionHeight);
        }

        if (state.loopBeats > 0.0)
        {
            const int left = xOf (analysis->grid.secondsAt (state.loopStart)), right = xOf (analysis->grid.secondsAt (state.loopStart + state.loopBeats));
            g.setColour (color::on.withAlpha (0.35f));
            g.fillRect (left, area.getY(), juce::jmax (2, right - left), area.getHeight());
        }
    }

    for (auto& cue : track->cues)
    {
        if (cue.slot < 0) continue;
        g.setColour (cue.color != 0 ? juce::Colour (0xff000000u | cue.color) : color::cue[(std::size_t) cue.slot % color::cue.size()]);
        g.fillRect (grid.x ((float) xOf (cue.seconds)), 0.0f, 1.5f, (float) getHeight());
    }

    if (drawnExit >= 0.0)
    {
        const auto x = (float) xOf (drawnExit);
        juce::Path tick;
        tick.addTriangle (x - 4.0f, 0.0f, x + 4.0f, 0.0f, x, 6.0f);
        g.setColour (color::agentText);
        g.fillPath (tick);
        g.setColour (color::agent);
        g.fillRect (grid.down (x - 0.5f, 0.0f, (float) getHeight()));
    }

    if (pointer >= 0 && isMouseOver())
    {
        g.setColour (color::text2);
        g.fillRect (grid.down ((float) pointer, 0.0f, (float) getHeight()));
    }

    g.setColour (color::playhead);
    g.fillRect (grid.x ((float) drawnX - 0.75f), 0.0f, 1.5f, (float) getHeight());
}

void Overview::jumpTo (int x)
{
    if (track == nullptr) return;
    source.seek (deck, juce::jlimit (0.0, length(), (double) x / juce::jmax (1, getWidth()) * length()));
}

// One click is enough on a deck that nobody hears. A playing one needs two, so that a slip costs nothing.
void Overview::mouseDown (const juce::MouseEvent& e)            { if (! source.snapshot().decks[(std::size_t) deck].isPlaying && e.mods.isLeftButtonDown()) jumpTo (e.x); }
void Overview::mouseDoubleClick (const juce::MouseEvent& e)     { if (source.snapshot().decks[(std::size_t) deck].isPlaying) jumpTo (e.x); }

Hint Overview::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (track == nullptr) return { "Overview", {} };
    const double at = (double) p.x / juce::jmax (1, getWidth()) * length();
    juce::String place = timeText (at);
    if (track->analysis != nullptr && track->analysis->grid.isValid())
        for (auto& s : track->analysis->sections)
            if (const auto beat = track->analysis->grid.beatAt (at); beat >= s.bar * 4.0 && beat < s.end() * 4.0) place = juce::String (std::string (nameOf (s.kind))) + ", bar " + juce::String ((int) (beat / 4.0) + 1) + ", " + place;
    return { place.substring (0, 1).toUpperCase() + place.substring (1), { { source.snapshot().decks[(std::size_t) deck].isPlaying ? "Double click" : "Click", "Jump there" } } };
}
}
