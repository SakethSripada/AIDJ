#include "Platter.h"
#include "ui/support/Format.h"
#include "ui/theme/ImageCache.h"
#include "ui/theme/Text.h"
#include <cmath>

namespace spritz::ui
{
namespace
{
constexpr double secondsPerTurn = 60.0 / (100.0 / 3.0), turn = juce::MathConstants<double>::twoPi;
constexpr double nudgePerTurn = 0.4;            // seconds: fine enough to ride a mix by hand
}

Platter::Platter (Source& s, int d) : source (s), deck (d)      { setTitle ("Platter of deck " + juce::String (d + 1)); }

juce::Rectangle<float> Platter::disc() const
{
    const auto side = (float) juce::jmin (getWidth(), getHeight());
    return getLocalBounds().toFloat().withSizeKeepingCentre (side, side).reduced (1.0f);
}

bool Platter::hitTest (int x, int y)
{
    const auto d = disc();
    return d.getCentre().getDistanceFrom ({ (float) x, (float) y }) <= d.getWidth() / 2.0f;
}

double Platter::angleOf (juce::Point<float> p) const    { return std::atan2 (p.y - disc().getCentreY(), p.x - disc().getCentreX()); }

Platter::Shown Platter::read() const
{
    Shown s;
    const auto& state = source.snapshot().decks[(std::size_t) deck];
    const auto& track = source.deck (deck).track;
    if (track == nullptr) return s;

    const auto* analysis = track->analysis.get();
    const double length = analysis != nullptr ? analysis->seconds : track->seconds;
    s.isLoaded = true;
    s.isPlaying = state.isPlaying;
    s.isLooping = state.loopBeats > 0.0;
    s.angle = (float) (std::fmod (state.sourceSeconds / secondsPerTurn, 1.0) * turn);
    s.progress = length > 0.0 ? (float) juce::jlimit (0.0, 1.0, state.sourceSeconds / length) : 0.0f;
    if (analysis == nullptr || ! analysis->grid.isValid())
    {
        s.place = timeText (state.sourceSeconds);
        s.next = analysis == nullptr ? "No beats yet" : juce::String();
        return s;
    }

    s.place = barText (state.beat);
    s.beat = (int) (((juce::int64) std::floor (state.beat) % 4 + 4) % 4);
    if (s.isLooping)
    {
        // Of a loop it says where in it the track is, because the bars go round.
        s.parts = juce::jlimit (1, 16, juce::roundToInt (state.loopBeats));
        s.beat = juce::jlimit (0, s.parts - 1, (int) std::floor ((state.beat - state.loopStart) / state.loopBeats * s.parts));
        s.section = "Loop";
        s.next = beatsText (source.deck (deck).loopPower);
        return s;
    }

    const auto& sections = analysis->sections;
    for (std::size_t i = 0; i < sections.size(); ++i)
    {
        const double end = sections[i].end() * 4.0;
        if (state.beat < sections[i].bar * 4.0 - 0.01 || state.beat >= end - 0.01) continue;
        const auto nameFor = [] (const Section& x) { const auto n = juce::String (std::string (nameOf (x.kind))); return n.substring (0, 1).toUpperCase() + n.substring (1); };
        const int bars = (int) std::ceil ((end - state.beat) / 4.0 - 0.001);
        s.section = nameFor (sections[i]);
        const auto after = i + 1 < sections.size() ? nameFor (sections[i + 1]) : juce::String ("End");
        s.next = (after == "Breakdown" ? juce::String ("Break") : after) + " in " + juce::String (bars);      // there is room for this much
        s.isNear = bars <= 4 && state.isPlaying;
    }
    return s;
}

void Platter::frame (double sinceLast)
{
    if (isScratching) source.scratch (deck, (float) (std::exchange (turned, 0.0) / turn * secondsPerTurn / juce::jmax (0.004, sinceLast)));
    if (auto now = read(); now != shown)
    {
        shown = std::move (now);
        repaint();
    }
}

void Platter::paint (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const auto area = grid.snapped (disc());
    const auto center = area.getCentre();
    const float radius = area.getWidth() / 2.0f;
    const auto strokeArc = [] (juce::Graphics& to, juce::Point<float> middle, float r, float from, float until, float width)
    {
        static thread_local juce::Path path;
        path.clear();
        path.addCentredArc (middle.x, middle.y, r, r, 0.0f, from, until, true);
        to.strokePath (path, juce::PathStrokeType (width));
    };

    // Disc and beats look the same for a whole beat, so they are kept as a picture.
    const juce::uint32 states = (shown.isLoaded ? 1u : 0u) | (shown.isPlaying ? 2u : 0u) | (shown.isLooping ? 4u : 0u);
    drawCached (g, grid, ImageCache::Kind::platter, area, { states, (juce::uint32) (shown.beat + 1), (juce::uint32) shown.parts }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        to.setColour (shown.isLoaded ? color::deep : color::canvas);
        to.fillEllipse (r);
        to.setColour (color::outline);
        to.drawEllipse (r.reduced (1.25f), 1.5f);
        if (shown.beat < 0) return;

        const float whole = juce::MathConstants<float>::twoPi, part = whole / (float) shown.parts, gap = shown.parts > 1 ? 0.10f : 0.0f;
        for (int i = 0; i < shown.parts; ++i)
        {
            to.setColour (i > shown.beat ? color::raised : i == shown.beat && shown.isPlaying ? color::on : color::outlineHover);
            strokeArc (to, r.getCentre(), r.getWidth() * 0.345f, part * (float) i + gap / 2.0f, part * (float) (i + 1) - gap / 2.0f, 4.0f);
        }
    });
    if (! shown.isLoaded) return;

    if (shown.progress > 0.001f)
    {
        g.setColour (color::deck[(std::size_t) deck]);
        strokeArc (g, center, radius - 1.75f, 0.0f, shown.progress * juce::MathConstants<float>::twoPi, 2.5f);
    }

    static thread_local juce::Path path;
    path.clear();
    path.startNewSubPath (center.getPointOnCircumference (radius * 0.77f, shown.angle));
    path.lineTo (center.getPointOnCircumference (radius - 6.0f, shown.angle));
    g.setColour (color::text);
    g.strokePath (path, juce::PathStrokeType (3.0f));

    const int width = juce::roundToInt (radius * 1.22f);
    const auto middle = juce::Rectangle<int> (width, 20).withCentre ({ getWidth() / 2, getHeight() / 2 });
    g.setColour (color::text);
    drawText (g, shown.place, TextStyle::title, middle, juce::Justification::centred);
    g.setColour (color::text3);
    drawText (g, shown.section, TextStyle::small, middle.translated (0, -15).reduced (6, 2), juce::Justification::centred);
    g.setColour (shown.isNear ? color::text : color::text3);
    drawText (g, shown.next, shown.isNear ? TextStyle::smallStrong : TextStyle::small, middle.translated (0, 15).reduced (4, 2), juce::Justification::centred);
}

void Platter::mouseDown (const juce::MouseEvent& e)
{
    const auto& state = source.snapshot().decks[(std::size_t) deck];
    if (! state.isLoaded || ! e.mods.isLeftButtonDown()) return;

    // The rim nudges, as on a player with a jog wheel; the top of a playing record stops it.
    const auto d = disc();
    isNudging = state.isPlaying && d.getCentre().getDistanceFrom (e.position) > d.getWidth() * 0.36f;
    isScratching = ! isNudging;
    lastAngle = angleOf (e.position);
    turned = 0.0;
}

void Platter::mouseDrag (const juce::MouseEvent& e)
{
    if (! isNudging && ! isScratching) return;
    const double now = angleOf (e.position), by = std::remainder (now - std::exchange (lastAngle, now), turn);
    if (isScratching) turned += by;
    else              source.nudge (deck, by / turn * nudgePerTurn * source.snapshot().bpm / 60.0);
}

void Platter::mouseUp (const juce::MouseEvent&)
{
    if (std::exchange (isScratching, false)) source.endScratch (deck);
    isNudging = false;
}

void Platter::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (source.snapshot().decks[(std::size_t) deck].isLoaded) source.nudge (deck, wheel.deltaY * 0.05);
}

Hint Platter::hintAt (juce::Point<int>, juce::ModifierKeys)
{
    if (! shown.isLoaded) return { "Platter", {} };
    if (! source.snapshot().decks[(std::size_t) deck].isPlaying) return { "Platter", { { "Turn", "Move the track" }, { "Wheel", "Finely" } } };
    return { "Platter, " + shown.section.toLowerCase() + ", " + shown.next.toLowerCase() + (shown.isLooping ? juce::String() : juce::String (" bars")), { { "Turn the rim", "Nudge" }, { "Turn the middle", "Scratch" }, { "Wheel", "Nudge" } } };
}
}
