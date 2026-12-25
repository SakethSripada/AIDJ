#include "SetStrip.h"
#include "ui/support/Format.h"
#include "ui/support/TrackDrag.h"
#include "ui/theme/PixelGrid.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include <cmath>

namespace spritz::ui
{
namespace
{
constexpr double nowPart = 0.25, barsInView = 340.0, phrase = 8.0, springsBackAfter = 4.0;
constexpr int rulerHeight = 13, rowGap = 2;
}

SetStrip::SetStrip (Source& s, const PlannedMoves& m) : source (s), moves (m)
{
    setOpaque (true);
    setTitle ("The set");
}

const plan::Timeline* SetStrip::timeline() const    { return moves.state() != nullptr ? moves.state()->timeline.get() : nullptr; }

double SetStrip::xOf (double beat) const
{
    const double width = getWidth() - size::laneHeader;
    return size::laneHeader + width * nowPart + ((beat - nowBeat()) / 4.0 - away.value()) * pixelsPerBar.value();
}

double SetStrip::beatAt (double x) const
{
    const double width = getWidth() - size::laneHeader;
    return nowBeat() + ((x - size::laneHeader - width * nowPart) / juce::jmax (0.01, pixelsPerBar.value()) + away.value()) * 4.0;
}

juce::Rectangle<int> SetStrip::blockArea (const plan::Timeline::Place& p) const
{
    const int top = getHeight() >= size::setStrip ? rulerHeight + 1 : 2;
    const int height = (getHeight() - top - rowGap - 2) / 2;
    const double shift = p.id == dragged ? draggedPhrases * phrase * 4.0 : 0.0;
    const int left = juce::roundToInt (xOf (p.startBeat + shift)), right = juce::roundToInt (xOf (p.endBeat));
    const auto row = juce::Rectangle<int>::leftTopRightBottom (left, 0, juce::jmax (left + 2, right), height).withY (top + (p.deck % 2) * (height + rowGap));
    return p.isLayer ? row.withTrimmedTop (height / 2) : row;
}

void SetStrip::frame (double seconds, double sinceLast)
{
    clock = seconds;
    if (pixelsPerBar.value() <= 0.0 && getWidth() > 0) pixelsPerBar.jump (juce::jmax (1.5, (getWidth() - size::laneHeader) / barsInView));
    const bool isMoving = pixelsPerBar.step (sinceLast, 0.001) | away.step (sinceLast, 0.01);
    if (away.target() != 0.0 && seconds - lookedAt > springsBackAfter && ! isMouseButtonDown (true)) away.to (0.0, motion::time::travel);

    // A bar is a few pixels, so there is something to do only a few times in a second.
    const int shift = juce::roundToInt (nowBeat() / 4.0 * pixelsPerBar.value() * 2.0);
    if (! isMoving && shift == drawnShift && drawn.get() == moves.state()) return;
    drawnShift = shift;
    drawn = source.state();
    repaint();
}

//==============================================================================
void SetStrip::paintBlock (juce::Graphics& g, const plan::Timeline::Place& place) const
{
    const auto area = blockArea (place);
    if (area.getRight() < size::laneHeader || area.getX() > getWidth()) return;

    const auto* item = moves.state()->plan->item (place.id);
    const bool isPast = place.endBeat < nowBeat(), isAutomatic = item != nullptr && item->isAutomatic;
    const float strength = isPast ? 0.45f : 1.0f;
    const auto edge = color::deck[(std::size_t) place.deck % color::deck.size()].withMultipliedAlpha (strength);

    if (isAutomatic)
    {
        // What the autopilot would do is only an outline, because anybody may still change it.
        static const float dashes[] { 4.0f, 3.0f };
        juce::Path outline, dashed;
        outline.addRectangle (area.toFloat().reduced (0.5f));
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, outline, dashes, 2);
        g.setColour (color::ground);
        g.fillRect (area);
        g.setColour (hovered == place.id ? color::text2 : color::textOff);
        g.fillPath (dashed);
    }
    else
    {
        g.setColour ((hovered == place.id ? color::controlHover : color::control).withMultipliedAlpha (strength));
        g.fillRect (area);
    }

    g.setColour (edge);
    g.fillRect (area.withWidth (3));

    // The title stays in view while its block goes out at the left.
    const auto track = source.track (place.track);
    auto text = area.withTrimmedLeft (9).withTrimmedRight (4);
    if (text.getX() < size::laneHeader + 6) text.setLeft (size::laneHeader + 6);
    if (track == nullptr || text.getWidth() < 14 || area.getHeight() < 11) return;
    g.setColour ((isAutomatic ? color::text3 : color::text).withMultipliedAlpha (isPast ? 0.6f : 1.0f));
    drawText (g, juce::String (track->title), TextStyle::label, text);
}

void SetStrip::paint (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.fillAll (color::ground);
    const bool hasRuler = getHeight() >= size::setStrip;
    const auto* time = timeline();

    if (time == nullptr || time->places.empty())
    {
        g.setColour (color::text3);
        drawText (g, "Set", TextStyle::label, { 12, 0, size::laneHeader - 12, getHeight() });
        drawText (g, dropAfter >= 0 ? "Drop to begin a set with this" : "Nothing is planned. Ask your agent for a set, or drop tracks here", TextStyle::body, getLocalBounds().withTrimmedLeft (size::laneHeader + 8));
        return;
    }

    g.saveState();
    g.reduceClipRegion (getLocalBounds().withTrimmedLeft (size::laneHeader));

    const int step = pixelsPerBar.value() * 64.0 < 90.0 ? 128 : pixelsPerBar.value() * 32.0 < 90.0 ? 64 : pixelsPerBar.value() * 16.0 < 90.0 ? 32 : 16;
    const int first = juce::jmax (0, (int) std::floor (beatAt (size::laneHeader) / 4.0 / step) * step), last = (int) std::ceil (beatAt (getWidth()) / 4.0);
    for (int bar = first; bar <= last; bar += step)
    {
        const auto x = (float) xOf (bar * 4.0);
        g.setColour (color::line);
        g.fillRect (grid.down (x, 0.0f, (float) getHeight()));
        if (! hasRuler || x < (float) size::laneHeader) continue;
        g.setColour (color::text3);
        drawText (g, juce::String (bar + 1), TextStyle::small, { juce::roundToInt (x) + 4, 0, 40, rulerHeight });
    }

    for (const bool layers : { false, true })
        for (auto& place : time->places) if (place.isLayer == layers) paintBlock (g, place);

    // Mixes: a line between the rows, as long as both are heard.
    for (auto& mix : time->mixes)
    {
        if (mix.endBeat < nowBeat()) continue;
        const float left = (float) xOf (mix.startBeat), right = (float) xOf (mix.endBeat);
        const int top = hasRuler ? rulerHeight + 1 : 2, middle = top + (getHeight() - top - rowGap - 2) / 2;
        g.setColour (color::agent);
        g.fillRect (juce::Rectangle<float> (left, (float) middle, juce::jmax (2.0f, right - left), (float) rowGap));
    }

    if (dropAfter >= 0)
    {
        double at = time->places.front().startBeat;
        for (auto& p : time->places) if (p.id == dropAfter) at = p.endBeat;
        g.setColour (color::on);
        g.fillRect (juce::Rectangle<double> (xOf (at) - 1.0, 0.0, 2.0, getHeight()).toFloat());
    }

    g.setColour (color::playhead);
    g.fillRect (grid.x ((float) xOf (nowBeat()) - 0.75f), 0.0f, 1.5f, (float) getHeight());
    g.restoreState();

    g.setColour (color::text);
    drawText (g, "Set", TextStyle::label, { 12, hasRuler ? 13 : 0, size::laneHeader - 14, hasRuler ? 16 : getHeight() });
    if (! hasRuler) return;
    g.setColour (color::text3);
    drawText (g, timeText (juce::jmax (0.0, time->endBeat - nowBeat()) * 60.0 / juce::jmax (1.0, source.snapshot().bpm)) + " left", TextStyle::small, { 12, 31, size::laneHeader - 14, 14 });
}

//==============================================================================
const plan::Timeline::Place* SetStrip::placeAt (juce::Point<int> p) const
{
    const auto* time = timeline();
    if (time == nullptr || p.x < size::laneHeader) return nullptr;

    const plan::Timeline::Place* found = nullptr;
    for (auto& place : time->places) if (blockArea (place).contains (p) && (found == nullptr || place.isLayer || ! found->isLayer)) found = &place;
    return found;
}

int SetStrip::itemBefore (double beat) const
{
    int id = 0;
    if (const auto* time = timeline())
        for (auto& p : time->places) if (! p.isLayer && (p.startBeat + p.endBeat) / 2.0 < beat) id = p.id;
    return id;
}

void SetStrip::edit (const juce::String& script, const juce::String& label)
{
    source.edit (script.toStdString(), label.toStdString(), [safe = SafePointer (this)] (std::string problem)
    {
        if (safe && ! problem.empty() && safe->onProblem) safe->onProblem (juce::String (problem));
    });
}

void SetStrip::mouseMove (const juce::MouseEvent& e)
{
    const auto* place = placeAt (e.getPosition());
    if (std::exchange (hovered, place != nullptr ? place->id : 0) != hovered) repaint();
}

void SetStrip::mouseDown (const juce::MouseEvent& e)
{
    held.press();
    awayBefore = away.value();
    const auto* place = placeAt (e.getPosition());
    const auto* plan = moves.state() != nullptr ? moves.state()->plan.get() : nullptr;
    dragged = 0;
    draggedPhrases = 0;

    if (e.mods.isPopupMenu())
    {
        if (place == nullptr || place->isLayer || plan == nullptr || place->startBeat <= nowBeat()) return;
        const auto ref = "i" + juce::String (place->id);
        juce::PopupMenu menu;
        menu.addItem ("Take out of the set", [safe = SafePointer (this), ref] { if (safe) safe->edit ("remove(" + ref + ")", "Take a track out"); });
        const auto* before = plan->before (place->id);
        const bool canMove = before != nullptr && timeline()->find (before->id) != nullptr && timeline()->find (before->id)->startBeat > nowBeat();
        menu.addItem ("Play earlier", canMove, false, [safe = SafePointer (this), ref, other = "i" + juce::String (before != nullptr ? before->id : 0)]
                      { if (safe) safe->edit ("move(" + ref + ", before=" + other + ")", "Play a track earlier"); });
        menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
        return;
    }

    // Moving a block moves the mix into it; what has begun stays.
    if (place != nullptr && ! place->isLayer && place->startBeat > nowBeat() && plan != nullptr && plan->mixInto (place->id) != nullptr) dragged = place->id;
}

void SetStrip::mouseDrag (const juce::MouseEvent& e)
{
    const int distance = e.getDistanceFromDragStartX();
    if (! held.move (std::abs (distance) > size::dragThreshold)) return;

    if (dragged != 0) draggedPhrases = juce::roundToInt (distance / pixelsPerBar.value() / phrase);
    else
    {
        lookedAt = clock;
        away.jump (awayBefore - distance / pixelsPerBar.value());
    }
    repaint();
}

void SetStrip::mouseUp (const juce::MouseEvent& e)
{
    const auto end = held.release();
    const int item = std::exchange (dragged, 0), phrases = std::exchange (draggedPhrases, 0);
    if (e.mods.isPopupMenu()) return;

    if (end == HeldDrag::End::click)
    {
        if (e.x >= size::laneHeader && timeline() != nullptr && onLook) onLook (beatAt (e.position.x));
        return;
    }

    if (item == 0 || phrases == 0) return;
    if (const auto* mix = moves.state()->plan->mixInto (item))
        edit ("x" + juce::String (mix->id) + ".at " + (phrases > 0 ? "+= " : "-= ") + juce::String (std::abs (phrases) * (int) phrase), phrases > 0 ? "Mix later" : "Mix sooner");
    repaint();
}

void SetStrip::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto* time = timeline();
    if (time == nullptr || ! onMixOpened) return;
    const double beat = beatAt (e.position.x), slack = 6.0 / pixelsPerBar.value() * 4.0;
    for (auto& mix : time->mixes) if (beat > mix.startBeat - slack && beat < mix.endBeat + slack) return onMixOpened (mix.id);
}

void SetStrip::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    if (std::abs (wheel.deltaX) > std::abs (wheel.deltaY))
    {
        lookedAt = clock;
        away.jump (away.value() - wheel.deltaX * 400.0 / pixelsPerBar.value());
    }
    else pixelsPerBar.to (juce::jlimit (0.5, 32.0, pixelsPerBar.target() * std::pow (2.0, wheel.deltaY * 1.5)), motion::time::wheel);
    repaint();
}

Hint SetStrip::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (draggedPhrases != 0) return { countText (std::abs (draggedPhrases) * (int) phrase, "bar", "bars") + (draggedPhrases > 0 ? " later" : " sooner"), { { "Esc", "Leave it" } } };
    const auto* place = placeAt (p);
    if (place == nullptr) return { "The set", { { "Click", "Look there" }, { "Wheel", "Zoom" }, { "Drop a track", "Put it there" } } };

    const auto track = source.track (place->track);
    const auto ahead = place->startBeat - nowBeat();
    Hint hint { (track != nullptr ? juce::String (track->title) : juce::String ("A track")) + " on Deck " + juce::String (place->deck + 1)
                    + (ahead > 0.0 ? ", " + distanceText (ahead) : place->endBeat > nowBeat() ? ", playing" : ", played"), { { "Click", "Look there" } } };
    if (ahead > 0.0) hint.actions.insert (hint.actions.end(), { { "Drag", "Mix sooner or later" }, { "Right click", "Take it out" } });
    return hint;
}

bool SetStrip::isInterestedInDragSource (const SourceDetails& d)    { return TrackDrag::read (d.description).has_value(); }

void SetStrip::itemDragMove (const SourceDetails& d)
{
    dropAfter = itemBefore (beatAt (d.localPosition.x));
    repaint();
}

void SetStrip::itemDropped (const SourceDetails& d)
{
    int after = std::exchange (dropAfter, -1);
    const auto drag = TrackDrag::read (d.description);
    juce::StringArray lines;
    if (drag) for (std::size_t i = 0; i < drag->tracks.size(); ++i)
    {
        const auto anchor = i > 0 ? "a" + juce::String ((int) i - 1) : after > 0 ? "i" + juce::String (after) : juce::String();
        lines.add ("a" + juce::String ((int) i) + " = add(t" + juce::String (drag->tracks[i]) + (anchor.isNotEmpty() ? ", after=" + anchor : juce::String()) + ")");
    }
    if (! lines.isEmpty()) edit (lines.joinIntoString ("\n"), lines.size() == 1 ? "Add a track" : "Add tracks");
    repaint();
}
}
