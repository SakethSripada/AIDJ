#include "StemBars.h"
#include "ui/controls/ParamLink.h"
#include "ui/controls/HoldMark.h"

namespace spritz::ui
{
namespace
{
/** From top to bottom, in the order that a listener notices them. */
constexpr std::array order { Stem::vocals, Stem::melody, Stem::bass, Stem::drums };
constexpr std::array names { "Vocal", "Melody", "Bass", "Drums" };
constexpr int gap = 4;

/** Faders of loudness go with the square, as those of the mixer do. */
float lengthOf (float gain)         { return std::sqrt (juce::jlimit (0.0f, 1.0f, gain)); }
}

StemBars::StemBars (Source& s, int d) : source (s), deck (d)    { setTitle ("Stems of deck " + juce::String (d + 1)); movedAt.fill (-100.0); }

juce::Rectangle<int> StemBars::barArea (int i) const
{
    const auto edge = [&] (int whole, int n) { return (whole + gap) * n / numStems; };
    if (isCompact)
    {
        // Side by side, each has the same room around its name.
        static const auto widths = [] { std::array<float, numStems> w {}; for (std::size_t n = 0; n < w.size(); ++n) w[n] = textWidth (names[n], TextStyle::label); return w; }();
        float before = 0.0f, all = 0.0f;
        for (int n = 0; n < numStems; ++n) { if (n < i) before += widths[(std::size_t) n]; all += widths[(std::size_t) n]; }
        const float room = ((float) (getWidth() - gap * (numStems - 1)) - all) / (float) numStems;
        const auto left = [&] (float names, int n) { return juce::roundToInt (names + (room + (float) gap) * (float) n); };
        return juce::Rectangle<int>::leftTopRightBottom (left (before, i), 0, left (before + widths[(std::size_t) i], i + 1) - gap, getHeight());
    }
    return juce::Rectangle<int>::leftTopRightBottom (0, edge (getHeight(), i), getWidth(), edge (getHeight(), i + 1) - gap);
}

int StemBars::barAt (juce::Point<int> p) const
{
    for (int i = 0; i < numStems; ++i) if (barArea (i).contains (p)) return i;
    return -1;
}

void StemBars::mute (bool isDown)
{
    const int stem = (int) order[(std::size_t) pressed];
    if (isDown) source.press (deck, booth::Button::muteStem, stem); else source.release (deck, booth::Button::muteStem, stem);
}

void StemBars::frame (double seconds)
{
    // A press may still become a drag, so the switch waits a moment. The booth turns it back if it is held for long.
    clock = seconds;
    if (pressed >= 0 && ! isDragging && ! isSwitched && seconds - pressedAt > 0.15)
    {
        isSwitched = true;
        mute (true);
    }

    const auto& now = source.snapshot();
    const auto& track = source.deck (deck).track;

    for (std::size_t i = 0; i < order.size(); ++i)
    {
        const auto id = engine::stemGain (deck, order[i]);
        Bar bar { now.value (id) };
        if (bar.gain != bars[i].gain && ! now.isHeld (id)) movedAt[i] = seconds;
        bar.holder = now.isHeld (id) ? Holder::hand : seconds - movedAt[i] < 0.35 && seconds > 1.0 ? Holder::agent : Holder::nobody;
        if (std::exchange (bars[i], bar) != bar) repaint (barArea ((int) i));
    }

    const bool has = track != nullptr && track->hasStems;
    if (std::exchange (hasStems, has) != has) repaint();
}

void StemBars::paint (juce::Graphics& g)
{
    for (int i = 0; i < numStems; ++i)
    {
        const auto& bar = bars[(std::size_t) i];
        const auto area = barArea (i);
        const bool isMuted = bar.gain <= 0.001f, isLit = hovered == i && hasStems;
        drawSunk (g, area.toFloat(), size::radiusControl, isLit ? color::wellHover : color::well);
        if (hasStems && ! isMuted)
            drawValue (g, area.toFloat(), lengthOf (bar.gain) * (float) area.getWidth(), bar.holder == Holder::agent ? color::agent.interpolatedWith (color::control, 0.45f) : isLit ? color::controlHover : color::control, size::radiusControl);

        g.setColour (! hasStems || isMuted ? color::textOff : color::text);
        const auto text = isCompact ? area : area.withTrimmedLeft (9);
        drawText (g, names[(std::size_t) i], TextStyle::label, text, isCompact ? juce::Justification::centred : juce::Justification::centredLeft);
        if (bar.holder == Holder::hand) drawHoldMark (g, area.withTrimmedRight (5).removeFromRight (10).toFloat().getCentre());
    }
}

void StemBars::mouseDown (const juce::MouseEvent& e)
{
    pressed = barAt (e.getPosition());
    isDragging = false;
    if (pressed < 0 || ! hasStems) { pressed = -1; return; }

    if (e.mods.isPopupMenu())
    {
        source.letGo (engine::stemGain (deck, order[(std::size_t) pressed]));
        pressed = -1;
        return;
    }
    isSwitched = false;
    pressedAt = clock;
    drag.begin (lengthOf (bars[(std::size_t) pressed].gain));
}

void StemBars::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed < 0 || isSwitched) return;
    const auto distance = e.position.x - e.mouseDownPosition.x;
    const bool wasDragging = std::exchange (isDragging, isDragging || std::abs (distance) > (float) size::dragThreshold);
    if (! isDragging) return;
    // Somebody who sets a level wants to hear it.
    if (! wasDragging && source.deck (deck).isMuted[(std::size_t) order[(std::size_t) pressed]]) { mute (true); mute (false); }
    const auto length = (float) drag.move (distance / (float) juce::jmax (40, barArea (pressed).getWidth()), e.mods.isShiftDown());
    source.set (engine::stemGain (deck, order[(std::size_t) pressed]), length * length);
}

void StemBars::mouseUp (const juce::MouseEvent& e)
{
    if (pressed >= 0 && isSwitched) mute (false);
    else if (pressed >= 0 && ! isDragging && e.getNumberOfClicks() < 2) { mute (true); mute (false); }
    pressed = -1;
}

void StemBars::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = barAt (e.getPosition());
    if (i < 0 || ! hasStems) return;
    const int stem = (int) order[(std::size_t) i];

    // The first of the two clicks has muted it.
    pressed = i;
    mute (true);
    mute (false);
    pressed = -1;
    source.press (deck, booth::Button::soloStem, stem);
    source.release (deck, booth::Button::soloStem, stem);
}

void StemBars::mouseMove (const juce::MouseEvent& e)    { if (const int i = barAt (e.getPosition()); std::exchange (hovered, i) != i) repaint(); }

Hint StemBars::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = barAt (p);
    if (i < 0) return { "Stems", {} };
    if (! hasStems) return { juce::String (names[(std::size_t) i]) + ": this track hasn't been separated yet", { { "Right click it in the library", "Separate into stems" } } };
    Hint hint { juce::String (names[(std::size_t) i]) + ", " + gainText (bars[(std::size_t) i].gain), { { "Click", "Mute" }, { "Hold", "Mute for as long" }, { "Double click", "Only this" }, { "Drag", "Level" } } };
    if (bars[(std::size_t) i].holder == Holder::hand) hint.actions.push_back ({ "Right click", "Held by you. Give it back" });
    return hint;
}
}
