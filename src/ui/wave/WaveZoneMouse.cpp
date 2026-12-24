#include "ui/support/Format.h"
#include "ui/support/TrackDrag.h"
#include "ui/wave/WaveZone.h"
#include <cmath>

namespace aidj::ui
{
namespace
{
constexpr double millisecondsPerPixel = 1.0;            // a playing deck is only ever nudged

const Cue* cueOf (const TrackRef& track, int slot)
{
    if (track != nullptr) for (auto& c : track->cues) if (c.slot == slot) return &c;
    return nullptr;
}

/** The track with one of its cues somewhere else. */
Track withCueAt (const Track& track, int slot, double seconds)
{
    auto changed = track;
    for (auto& c : changed.cues) if (c.slot == slot) c.seconds = seconds;
    return changed;
}
}

void WaveZone::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    const auto at = e.getPosition();
    const int lane = laneAt (at.y);
    if (lane < 0 || e.mods.isPopupMenu()) return;
    dragDeck = decks[(std::size_t) lane];
    const auto& state = source.snapshot().decks[(std::size_t) dragDeck];

    if (at.x < size::laneHeader)
    {
        if (state.isTaken) source.giveBackDeck (dragDeck);
        return;
    }

    for (auto& mark : moveMarks)
        if (mark.area.contains (at))
        {
            if (onMoveClicked) onMoveClicked (mark.move);
            return;
        }

    for (auto& mark : cueMarks)
        if (mark.flag.contains (at) && mark.deck == dragDeck)
        {
            drag = Drag::cue;
            dragSlot = mark.slot;
            dragValue = mark.secondsPerPixel;
            return;
        }

    if (state.loopBeats > 0.0)
    {
        const auto a = axis();
        const double pixelsPerBeat = a.pixelsPerBeat;       // of the track too, as good as it matters for a handle
        const double left = a.toX (source.snapshot().beat) + (state.loopStart - state.beat) * pixelsPerBeat, right = left + state.loopBeats * pixelsPerBeat;
        if (std::abs (at.x - left) < 7.0)       drag = Drag::loopStart;
        else if (std::abs (at.x - right) < 7.0) drag = Drag::loopEnd;
        if (drag != Drag::none) return;
    }

    if (! state.isLoaded) return;
    drag = state.isPlaying ? Drag::nudge : Drag::scratch;
    dragged = 0.0;
    dragValue = 0.0;
}

void WaveZone::mouseDrag (const juce::MouseEvent& e)
{
    const auto& now = source.snapshot();
    if (dragDeck < 0) return;
    const auto& state = now.decks[(std::size_t) dragDeck];
    const double distance = e.position.x - e.mouseDownPosition.x;
    const double moved = distance - std::exchange (dragValue, distance);
    const bool isFree = e.mods.isShiftDown();

    if (drag == Drag::nudge)
        source.nudge (dragDeck, -moved * millisecondsPerPixel / 1000.0 * now.bpm / 60.0);
    else if (drag == Drag::scratch)
        dragged += moved;
    else if (drag == Drag::loopStart || drag == Drag::loopEnd)
    {
        const double at = state.beat + axis().toBeat (e.position.x) - now.beat;
        const double snapped = isFree ? at : std::round (at);
        const double end = state.loopStart + state.loopBeats;
        if (drag == Drag::loopStart && snapped < end - 0.02)                source.setLoop (dragDeck, snapped, end - snapped);
        else if (drag == Drag::loopEnd && snapped > state.loopStart + 0.02) source.setLoop (dragDeck, state.loopStart, snapped - state.loopStart);
    }
}

void WaveZone::mouseUp (const juce::MouseEvent& e)
{
    const auto was = std::exchange (drag, Drag::none);
    if (was == Drag::scratch) source.endScratch (dragDeck);

    if (was == Drag::cue)
    {
        const auto track = source.deck (dragDeck).track;
        const auto* cue = cueOf (track, dragSlot);
        const double distance = e.position.x - e.mouseDownPosition.x;

        if (std::abs (distance) < size::dragThreshold)
        {
            source.press (dragDeck, booth::Button::hotCue, dragSlot);
            source.release (dragDeck, booth::Button::hotCue, dragSlot);
        }
        else if (cue != nullptr)
        {
            const auto secondsPerPixel = source.snapshot().bpm > 0 ? 60.0 / source.snapshot().bpm / axis().pixelsPerBeat : 0.0;
            double seconds = juce::jmax (0.0, cue->seconds + distance * secondsPerPixel);
            if (! e.mods.isShiftDown() && track->analysis != nullptr && track->analysis->grid.isValid())
                seconds = track->analysis->grid.secondsAt (std::round (track->analysis->grid.beatAt (seconds)));
            source.updateTrack (withCueAt (*track, dragSlot, seconds));
        }
    }

    dragDeck = -1;
}

void WaveZone::mouseDoubleClick (const juce::MouseEvent& e)
{
    // On the ruler it leads back to what is heard.
    if (rulerArea().contains (e.getPosition())) lookAtNow();
}

void WaveZone::mouseMove (const juce::MouseEvent& e)
{
    const auto at = e.getPosition();
    const auto isOver = [&] (auto& marks, auto area) { return std::any_of (marks.begin(), marks.end(), [&] (auto& m) { return area (m).contains (at); }); };
    const bool isOnMark = isOver (moveMarks, [] (auto& m) { return m.area; }) || isOver (cueMarks, [] (auto& m) { return m.flag; });
    setMouseCursor (isOnMark ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
}

void WaveZone::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
    {
        ahead.to (ahead.target() - wheel.deltaX * (wheel.isReversed ? -1.0 : 1.0) * 600.0 / zoom.value(), wheel.isSmooth ? 0.0 : motion::time::wheel);
        lookingSince = clock;
        return;
    }

    zoomBy (std::pow (2.0, (double) wheel.deltaY * (wheel.isReversed ? -1.0 : 1.0) * 1.5));
}

void WaveZone::mouseMagnify (const juce::MouseEvent&, float factor)     { zoom.jump (limitZoom (zoom.target() * factor)); }

Hint WaveZone::hintAt (juce::Point<int> at, juce::ModifierKeys)
{
    for (auto& mark : moveMarks)
        if (mark.area.contains (at))
            return { "Planned " + distanceText (mark.move.startBeat - source.snapshot().beat) + ": " + mark.move.label, { { "Click", "Show it under Next" } } };

    for (auto& mark : cueMarks)
        if (mark.flag.contains (at))
        {
            const auto* cue = cueOf (source.deck (mark.deck).track, mark.slot);
            return { "Cue " + juce::String::charToString ((juce::juce_wchar) ('A' + mark.slot)) + (cue != nullptr && ! cue->name.empty() ? ", " + juce::String (cue->name) : juce::String()),
                     { { "Click", "Jump there" }, { "Drag", "Move, by beats" }, { "Shift drag", "Freely" } } };
        }

    const int lane = laneAt (at.y);
    if (lane < 0) return { "Bars of the set", { { "Double click", "Back to now" } } };
    const auto name = "Deck " + juce::String (decks[(std::size_t) lane] + 1);
    const auto& state = source.snapshot().decks[(std::size_t) decks[(std::size_t) lane]];
    if (at.x < size::laneHeader) return state.isTaken ? Hint { name + ", held by you", { { "Click", "Give it back" } } } : Hint { name, {} };
    if (! state.isLoaded) return { name, { { "Drop a track", "Load" }, { "Wheel", "Zoom" } } };
    return { name, { { "Drag", state.isPlaying ? "Nudge" : "Scratch" }, { "Wheel", "Zoom" }, { "Sideways wheel", "Look ahead" } } };
}

//==============================================================================
bool WaveZone::isInterestedInDragSource (const SourceDetails& d)     { return TrackDrag::read (d.description).has_value(); }

void WaveZone::itemDragMove (const SourceDetails& d)     { if (const int lane = laneAt (d.localPosition.y); std::exchange (dropLane, lane) != lane) repaint(); }
void WaveZone::itemDragExit (const SourceDetails&)       { dropLane = -1; repaint(); }

void WaveZone::itemDropped (const SourceDetails& d)
{
    const int lane = std::exchange (dropLane, -1);
    repaint();
    if (lane >= 0 && onDrop) onDrop (decks[(std::size_t) lane], d.description, juce::ModifierKeys::getCurrentModifiers());
}
}
