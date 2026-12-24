#include "Platter.h"
#include "ui/support/Format.h"
#include "ui/theme/ImageCache.h"
#include "ui/theme/Text.h"
#include <cmath>

namespace aidj::ui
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

void Platter::frame (double sinceLast)
{
    const auto& state = source.snapshot().decks[(std::size_t) deck];
    const auto& status = source.deck (deck);

    if (isScratching) source.scratch (deck, (float) (std::exchange (turned, 0.0) / turn * secondsPerTurn / juce::jmax (0.004, sinceLast)));

    const bool loaded = status.track != nullptr;
    const double length = loaded ? (status.track->analysis != nullptr ? status.track->analysis->seconds : status.track->seconds) : 0.0;
    const auto a = (float) (std::fmod (state.sourceSeconds / secondsPerTurn, 1.0) * turn);
    const auto p = length > 0.0 ? (float) juce::jlimit (0.0, 1.0, state.sourceSeconds / length) : 0.0f;
    const auto text = loaded ? barText (state.beat) : juce::String();
    const auto label = ! loaded ? juce::String() : state.isPlaying ? juce::String (state.loopBeats > 0.0 ? "Loop" : "Bar") : juce::String ("Cued");
    if (a == angle && p == progress && text == place && label == below && loaded == isLoaded) return;

    angle = a;
    progress = p;
    place = text;
    below = label;
    isLoaded = loaded;
    repaint();
}

void Platter::paint (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const auto area = grid.snapped (disc());
    const auto center = area.getCentre();
    const float radius = area.getWidth() / 2.0f;

    drawCached (g, grid, ImageCache::Kind::platter, area, { isLoaded }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        to.setColour (isLoaded ? color::deep : color::canvas);
        to.fillEllipse (r);
        to.setColour (color::outline);
        to.drawEllipse (r.reduced (1.25f), 1.5f);
    });

    if (! isLoaded) return;

    static thread_local juce::Path path;
    if (progress > 0.001f)
    {
        path.clear();
        path.addCentredArc (center.x, center.y, radius - 1.75f, radius - 1.75f, 0.0f, 0.0f, progress * juce::MathConstants<float>::twoPi, true);
        g.setColour (color::deck[(std::size_t) deck]);
        g.strokePath (path, juce::PathStrokeType (2.5f));
    }

    path.clear();
    path.startNewSubPath (center.getPointOnCircumference (radius * 0.66f, angle));
    path.lineTo (center.getPointOnCircumference (radius - 7.0f, angle));
    g.setColour (color::text);
    g.strokePath (path, juce::PathStrokeType (2.5f));

    const auto middle = juce::Rectangle<int> (getWidth(), 20).withCentre ({ getWidth() / 2, getHeight() / 2 - 4 });
    drawText (g, place, TextStyle::title, middle, juce::Justification::centred);
    g.setColour (color::text3);
    drawText (g, below, TextStyle::small, middle.translated (0, 16), juce::Justification::centred);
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
    if (! isLoaded) return { "Platter", {} };
    if (! source.snapshot().decks[(std::size_t) deck].isPlaying) return { "Platter", { { "Turn", "Move the track" }, { "Wheel", "Finely" } } };
    return { "Platter", { { "Turn the rim", "Nudge" }, { "Turn the middle", "Scratch" }, { "Wheel", "Nudge" } } };
}
}
