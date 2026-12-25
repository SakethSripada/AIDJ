#include "plan/Moves.h"
#include "ui/deck/CueMenu.h"
#include "ui/support/Format.h"
#include "ui/wave/WaveZone.h"
#include <cmath>

namespace spritz::ui
{
namespace
{
constexpr double millisecondsPerPixel = 1.0;            // a playing deck is only ever nudged
constexpr double shortestLoop = 1.0 / 32.0;             // beats
}

void WaveZone::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    hasMoved = false;
    dragged = dragValue = 0.0;
    dragDeck = -1;
    const auto at = e.getPosition();
    const int lane = laneAt (at.y);
    if (lane < 0) return;
    const int deck = decks[(std::size_t) lane];
    const auto& state = source.snapshot().decks[(std::size_t) deck];

    if (at.x < size::laneHeader)
    {
        if (e.mods.isPopupMenu())   openLaneMenu (deck);
        else if (state.isTaken)     source.giveBackDeck (deck);
        return;
    }

    for (auto& mark : cueMarks)
        if (mark.flag.contains (at) && mark.deck == deck)
        {
            if (e.mods.isPopupMenu()) return openCueMenu (mark);
            drag = Drag::cue;
            dragDeck = deck;
            dragSlot = mark.slot;
            cueSeconds = -1.0;
            return;
        }

    for (auto& mark : moveMarks)
        if (mark.area.contains (at))
        {
            chosen = mark.move;
            repaint();
            if (e.mods.isPopupMenu()) return openMoveMenu (mark.move);
            drag = Drag::move;
            dragDeck = deck;
            if (onMoveClicked) onMoveClicked (mark.move);
            return;
        }
    if (chosen) { chosen.reset(); repaint(); }
    if (e.mods.isPopupMenu()) return openLaneMenu (deck, axis().toBeat (at.x));
    dragDeck = deck;

    if (gridEdit != nullptr && deck == gridDeck)
    {
        gridEdit->begin();
        drag = Drag::grid;
        return;
    }

    for (auto& mark : loopMarks)
    {
        if (mark.deck != deck || at.x < mark.bar.getX() - 6 || at.x > mark.bar.getRight() + 6) continue;
        const int toStart = std::abs (at.x - mark.bar.getX()), toEnd = std::abs (at.x - mark.bar.getRight());
        loopBefore = { state.loopStart, state.loopBeats };
        if (juce::jmin (toStart, toEnd) < 7)    drag = toStart < toEnd ? Drag::loopStart : Drag::loopEnd;
        else if (mark.bar.contains (at))        drag = Drag::loopBody;
        if (drag != Drag::none) return;
    }

    if (state.isLoaded) drag = state.isPlaying ? Drag::nudge : Drag::scratch;
}

void WaveZone::dragLoop (const juce::MouseEvent& e)
{
    const double by = (e.position.x - e.mouseDownPosition.x) / axis().pixelsPerBeat;
    const double start = loopBefore.start, end = start + loopBefore.beats;
    const auto placed = [&e] (double beat) { return e.mods.isShiftDown() ? beat : std::round (beat); };
    auto now = loopBefore;

    if (drag == Drag::loopBody)         now.start = start + placed (by);
    else if (drag == Drag::loopEnd)     now.beats = juce::jmax (e.mods.isShiftDown() ? shortestLoop : 1.0, placed (end + by) - start);
    else
    {
        now.start = juce::jmin (placed (start + by), end - shortestLoop);
        now.beats = end - now.start;
    }

    const auto& state = source.snapshot().decks[(std::size_t) dragDeck];
    if (now.start != state.loopStart || now.beats != state.loopBeats) source.setLoop (dragDeck, now.start, now.beats);
}

void WaveZone::dragCue (const juce::MouseEvent& e)
{
    const auto track = source.deck (dragDeck).track;
    const auto* cue = cueIn (track, dragSlot);
    if (cue == nullptr) return;
    double secondsPerPixel = 0.0;
    for (auto& mark : cueMarks) if (mark.deck == dragDeck && mark.slot == dragSlot) secondsPerPixel = mark.secondsPerPixel;
    if (secondsPerPixel <= 0.0) return;

    cueSeconds = juce::jmax (0.0, cue->seconds + (e.position.x - e.mouseDownPosition.x) * secondsPerPixel);
    if (const auto* grid = gridOf (dragDeck, *track); grid != nullptr && ! e.mods.isShiftDown()) cueSeconds = juce::jmax (0.0, grid->secondsAt (std::round (grid->beatAt (cueSeconds))));
}

void WaveZone::mouseDrag (const juce::MouseEvent& e)
{
    if (dragDeck < 0 || drag == Drag::none) return;
    const auto& now = source.snapshot();
    const double distance = e.position.x - e.mouseDownPosition.x;
    const double moved = distance - std::exchange (dragValue, distance);
    hasMoved = hasMoved || std::abs (distance) >= size::dragThreshold;

    switch (drag)
    {
        case Drag::nudge:       source.nudge (dragDeck, -moved * millisecondsPerPixel / 1000.0 * now.bpm / 60.0); break;
        case Drag::scratch:     dragged += moved; break;
        case Drag::loopStart:
        case Drag::loopEnd:
        case Drag::loopBody:    if (hasMoved) dragLoop (e); break;
        case Drag::cue:         if (hasMoved) dragCue (e); break;

        case Drag::move:
            if (! hasMoved || ! chosen) break;
            carried = chosen;
            carriedBeats = std::round (distance / axis().pixelsPerBeat);
            if (moves.moveScript (*chosen, carriedBeats, now.beat).empty()) carriedBeats = 0.0;
            break;

        case Drag::grid:
        {
            // Alt keeps the first line and draws the others along, for an error that grows.
            const double secondsPerPixel = 60.0 / juce::jmax (20.0, now.bpm) * juce::jmax (0.1, now.decks[(std::size_t) dragDeck].rate) / axis().pixelsPerBeat;
            const double by = moved * secondsPerPixel * (e.mods.isShiftDown() ? 0.1 : 1.0);
            if (e.mods.isAltDown()) gridEdit->stretch (now.decks[(std::size_t) dragDeck].sourceSeconds, by); else gridEdit->shift (by);
            break;
        }
        case Drag::none:        break;
    }
}

void WaveZone::dropCue()
{
    const double to = std::exchange (cueSeconds, -1.0);
    if (! hasMoved)
    {
        source.press (dragDeck, booth::Button::hotCue, dragSlot);
        source.release (dragDeck, booth::Button::hotCue, dragSlot);
    }
    else if (to >= 0.0) changeCue (source, dragDeck, dragSlot, [to] (Cue& c) { c.seconds = to; });
}

void WaveZone::mouseUp (const juce::MouseEvent&)
{
    const auto was = std::exchange (drag, Drag::none);
    if (was == Drag::scratch) source.endScratch (dragDeck);
    if (was == Drag::cue)     dropCue();
    if (was == Drag::move && carried)
    {
        if (const auto script = moves.moveScript (*carried, carriedBeats, source.snapshot().beat); ! script.empty() && onEdit)
            onEdit (script, carriedBeats > 0.0 ? "Move later: " + carried->label : "Move sooner: " + carried->label);
        else if (onProblem && hasMoved && moves.moveScript (*carried, 1.0, source.snapshot().beat).empty())
            onProblem (carried->startBeat < source.snapshot().beat + PlannedMoves::lockedBeats ? "This begins within two bars, so it stays as it is" : "This is part of its track. Change it under Next, or ask the agent");
    }
    carried.reset();
    carriedBeats = 0.0;
    dragDeck = -1;
    repaint();
}

bool WaveZone::cancelDrag()
{
    const auto was = std::exchange (drag, Drag::none);
    if (was == Drag::none) return false;
    if (was == Drag::scratch)   source.endScratch (dragDeck);
    if (was == Drag::loopStart || was == Drag::loopEnd || was == Drag::loopBody) source.setLoop (dragDeck, loopBefore.start, loopBefore.beats);
    if (was == Drag::grid && gridEdit != nullptr) gridEdit->undo();
    cueSeconds = -1.0;
    carried.reset();
    carriedBeats = 0.0;
    dragDeck = -1;
    repaint();
    return true;
}

bool WaveZone::removeChosenMove()
{
    if (! chosen) return false;
    const auto move = *std::exchange (chosen, std::nullopt);
    repaint();
    if (const auto script = moves.removeScript (move, source.snapshot().beat); ! script.empty() && onEdit) onEdit (script, "Take out: " + move.label);
    else if (onProblem) onProblem (move.startBeat < source.snapshot().beat + PlannedMoves::lockedBeats ? "This begins within two bars, so it stays as it is" : "A track is taken out in the set at the top");
    return true;
}

void WaveZone::mouseDoubleClick (const juce::MouseEvent& e)
{
    // On the ruler it leads back to what is heard.
    if (rulerArea().contains (e.getPosition())) lookAtNow();
}

void WaveZone::mouseMove (const juce::MouseEvent& e)
{
    const auto at = e.getPosition();
    auto shape = juce::MouseCursor::NormalCursor;
    for (auto& m : loopMarks)
    {
        const bool isAtEdge = juce::jmin (std::abs (at.x - m.bar.getX()), std::abs (at.x - m.bar.getRight())) < 7;
        if (const int lane = laneAt (at.y); lane >= 0 && decks[(std::size_t) lane] == m.deck && isAtEdge) shape = juce::MouseCursor::LeftRightResizeCursor;
        else if (m.bar.contains (at)) shape = juce::MouseCursor::DraggingHandCursor;
    }
    for (auto& m : moveMarks) if (m.area.contains (at)) shape = juce::MouseCursor::PointingHandCursor;
    for (auto& m : cueMarks) if (m.flag.contains (at)) shape = juce::MouseCursor::PointingHandCursor;
    setMouseCursor (shape);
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

//==============================================================================
void WaveZone::openCueMenu (const CueMark& mark)     { ui::openCueMenu (*this, source, mark.deck, mark.slot, localAreaToGlobal (mark.flag)); }

void WaveZone::openMoveMenu (const PlannedMove& move)
{
    const double now = source.snapshot().beat;
    juce::PopupMenu menu;
    menu.addItem ("Show it under Next", move.mix != 0, false, [safe = SafePointer (this), move] { if (safe && safe->onMoveClicked) safe->onMoveClicked (move); });
    const auto shift = [&] (const char* name, double beats)
    {
        const auto script = moves.moveScript (move, beats, now);
        menu.addItem (name, ! script.empty(), false, [safe = SafePointer (this), script, label = move.label] { if (safe && safe->onEdit) safe->onEdit (script, "Move: " + label); });
    };
    menu.addSeparator();
    shift ("A bar sooner", -4.0);
    shift ("A bar later", 4.0);
    menu.addSeparator();
    menu.addItem ("Take it out", ! moves.removeScript (move, now).empty(), false, [safe = SafePointer (this), move] { if (safe) { safe->chosen = move; safe->removeChosenMove(); } });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

juce::PopupMenu WaveZone::menuOfMoves (int deck, double beat)
{
    juce::PopupMenu menu;
    for (auto& m : plan::moves())
    {
        const auto script = moves.addScript (deck, beat, m.name, source.snapshot().beat);
        if (script.empty()) return {};
        const juce::String name (std::string (m.name));
        const auto label = name.substring (0, 1).toUpperCase() + name.substring (1);
        const auto& track = source.deck (deck).track;
        menu.addItem (label, ! m.needsStems || track == nullptr || track->hasStems, false, [safe = SafePointer (this), script, label] { if (safe && safe->onEdit) safe->onEdit (script, label); });
    }
    return menu;
}

void WaveZone::openLaneMenu (int deck, std::optional<double> beat)
{
    juce::PopupMenu menu;
    const auto safe = SafePointer (this);
    const auto& track = source.deck (deck).track;
    menu.addItem ("Edit the beat grid", track != nullptr && track->analysis != nullptr, false, [safe, deck] { if (safe && safe->onEditGrid) safe->onEditGrid (deck); });
    menu.addItem ("Give this deck back to the plan", source.snapshot().decks[(std::size_t) deck].isTaken, false, [safe, deck] { if (safe) safe->source.giveBackDeck (deck); });
    if (const auto list = beat ? menuOfMoves (deck, *beat) : juce::PopupMenu(); list.getNumItems() > 0) menu.addSubMenu ("Put a move here", list);
    menu.addSeparator();
    menu.addSectionHeader ("Colors of the waves");
    for (const auto& [name, value] : { std::pair ("Low, mid and high", Style::bands), std::pair ("Color of the deck", Style::deckColor), std::pair ("Four stems", Style::stems) })
        menu.addItem (name, true, style == value, [safe, v = value] { if (safe) safe->setStyle (v); });
    menu.addSectionHeader ("Playhead");
    menu.addItem ("At a third, to see more of what comes", true, playheadPart < 0.45, [safe] { if (safe) safe->setPlayhead (0.36); });
    menu.addItem ("In the middle", true, playheadPart >= 0.45, [safe] { if (safe) safe->setPlayhead (0.5); });
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

Hint WaveZone::hintAt (juce::Point<int> at, juce::ModifierKeys)
{
    // While something is dragged the bar says what letting go would do.
    if (drag == Drag::cue && cueSeconds >= 0.0)
    {
        const auto& track = source.deck (dragDeck).track;
        const auto* grid = track != nullptr ? gridOf (dragDeck, *track) : nullptr;
        return { "Cue " + letterOf (dragSlot) + " to " + (grid != nullptr ? barText (grid->beatAt (cueSeconds)) : timeText (cueSeconds)), { { "Shift", "Between beats" }, { "Esc", "Leave it" } } };
    }
    if (drag == Drag::move && carried)
    {
        const auto beats = juce::roundToInt (std::abs (carriedBeats));
        return { carried->label + (beats == 0 ? juce::String (", where it was") : ", " + countText (beats, "beat", "beats") + (carriedBeats > 0.0 ? " later" : " sooner")), { { "Esc", "Leave it" } } };
    }
    if (drag == Drag::grid) return { "The lines move, the sound stays", { { "Shift", "Finely" }, { "Alt", "Stretch from the first line" }, { "Esc", "Back" } } };
    if (drag == Drag::loopStart || drag == Drag::loopEnd || drag == Drag::loopBody) return { "Loop", { { "Shift", "Between beats" }, { "Esc", "As it was" } } };

    for (auto& mark : cueMarks)
        if (mark.flag.contains (at))
        {
            const auto* cue = cueIn (source.deck (mark.deck).track, mark.slot);
            return { "Cue " + letterOf (mark.slot) + (cue != nullptr && ! cue->name.empty() ? ", " + juce::String (cue->name) : juce::String()),
                     { { "Click", "Jump there" }, { "Drag", "Move" }, { "Right click", "Name, color, delete" } } };
        }

    for (auto& mark : moveMarks)
        if (mark.area.contains (at))
        {
            Hint hint { "Planned " + distanceText (mark.move.startBeat - source.snapshot().beat) + ": " + mark.move.label, { { "Click", "Show it under Next" } } };
            if (! moves.moveScript (mark.move, 4.0, source.snapshot().beat).empty() || ! moves.moveScript (mark.move, -4.0, source.snapshot().beat).empty()) hint.actions.push_back ({ "Drag", "Sooner or later" });
            if (! moves.removeScript (mark.move, source.snapshot().beat).empty()) hint.actions.push_back ({ "Delete", "Take it out" });
            return hint;
        }

    for (auto& mark : loopMarks) if (mark.bar.contains (at)) return { "Loop", { { "Drag", "Move it" }, { "Drag an end", "Length" } } };

    const int lane = laneAt (at.y);
    if (lane < 0) return { "Bars of the set", { { "Double click", "Back to now" } } };
    const int deck = decks[(std::size_t) lane];
    const auto name = "Deck " + juce::String (deck + 1);
    const auto& state = source.snapshot().decks[(std::size_t) deck];
    if (at.x < size::laneHeader) return state.isTaken ? Hint { name + ", held by you", { { "Click", "Give it back" } } } : Hint { name, {} };
    if (gridEdit != nullptr && deck == gridDeck) return { "Beat grid of " + name, { { "Drag", "Move the lines" }, { "Alt drag", "Stretch" }, { "Enter", "Save" }, { "Esc", "Leave it" } } };
    if (! state.isLoaded) return { name, { { "Drop a track", "Load" }, { "Wheel", "Zoom" } } };
    return { name, { { "Drag", state.isPlaying ? "Nudge" : "Move the track" }, { "Wheel", "Zoom" }, { "Sideways wheel", "Look ahead" }, { "Right click", "Moves, grid, colors" } } };
}

//==============================================================================
bool WaveZone::isInterestedInDragSource (const SourceDetails& d)     { return TrackDrag::read (d.description).has_value(); }

void WaveZone::itemDragMove (const SourceDetails& d)
{
    const int lane = laneAt (d.localPosition.y);
    const auto answer = lane >= 0 && onAskDrop ? onAskDrop (decks[(std::size_t) lane], d.description) : DropAnswer();
    if (std::exchange (dropLane, lane) != lane || answer.text != dropAnswer.text) repaint();
    dropAnswer = answer;
}

void WaveZone::itemDragExit (const SourceDetails&)       { dropLane = -1; repaint(); }

void WaveZone::itemDropped (const SourceDetails& d)
{
    const int lane = std::exchange (dropLane, -1);
    repaint();
    if (lane >= 0 && onDrop) onDrop (decks[(std::size_t) lane], d.description, juce::ModifierKeys::getCurrentModifiers());
}
}
