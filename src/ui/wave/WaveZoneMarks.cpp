#include "ui/support/Format.h"
#include "ui/wave/WaveMeasures.h"
#include "ui/wave/WaveZone.h"
#include <cmath>

// What lies on the waves: bars, sections, cues, loops, and what the plan will do.
namespace aidj::ui
{
using wave::lineWidth;

namespace
{
/** Below the name of the move that starts a track, a flag at the same place would cover it. */
int flagTop (const WaveStretch& s, juce::Rectangle<int> area, const WaveAxis& a, int x, float scale)
{
    const bool isBelowStart = s.isAhead && std::abs (a.toX (s.startBeat) - x) < 40.0 * scale;
    return area.getY() + (isBelowStart ? lineWidth (scale, wave::moveBar) : 0);
}

int pixelOf (const WaveStretch& s, const WaveAxis& a, double seconds)      { return (int) std::floor (a.toX (s.beatAt (seconds)) + 0.5); }
}

juce::Rectangle<int> WaveZone::flagOf (int deck, int slot) const
{
    for (auto& m : cueMarks) if (m.deck == deck && m.slot == slot) return m.flag;
    return {};
}

juce::Rectangle<int> WaveZone::loopBarOf (int deck) const
{
    for (auto& m : loopMarks) if (m.deck == deck) return m.bar;
    return {};
}

juce::Rectangle<int> WaveZone::areaOf (const PlannedMove& move) const
{
    for (auto& m : moveMarks) if (m.move == move) return m.area;
    return {};
}

void WaveZone::paintMarks (PixelCanvas& canvas, const WaveLane& lane, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    const int line = lineWidth (scale), tick = lineWidth (scale, 5.0f);
    const int barsBetween = wave::barStep (a.pixelsPerBeat * 4.0, 24.0 * scale);
    const auto& state = source.snapshot().decks[(std::size_t) lane.deck];

    for (auto& part : lane.parts)
        for (auto& s : part.stretches)
        {
            if (const auto* grid = gridOf (lane.deck, *part.track))
            {
                if (state.loopBeats > 0.0 && (lane.isTaken || ! s.isAhead) && lane.parts.size() == 1) paintLoop (canvas, lane, s, *grid, area, a, scale);

                // Ticks at both edges in front of the wave say where the bars are when it is loud.
                const double last = grid->beatAt (s.endSeconds);
                for (auto bar = (juce::int64) std::ceil (grid->beatAt (s.startSeconds) / 4.0 - 1.0e-6); (double) bar * 4.0 < last; ++bar)
                {
                    if (bar % barsBetween != 0) continue;
                    const int at = pixelOf (s, a, grid->secondsAt ((double) bar * 4.0));
                    for (const int y : { area.getY(), area.getBottom() - tick }) canvas.fill ({ at, y, line, tick }, color::rail);
                }
                if ((float) area.getHeight() >= wave::laneForNames * scale) paintSections (canvas, part, s, area, a, scale);
            }
            paintCues (canvas, lane, part, s, area, a, scale);
        }
}

/** The loop is tinted, and its bar at the bottom says how long it is and moves it. */
void WaveZone::paintLoop (PixelCanvas& canvas, const WaveLane& lane, const WaveStretch& s, const BeatGrid& grid, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    const auto& state = source.snapshot().decks[(std::size_t) lane.deck];
    const int line = lineWidth (scale), height = lineWidth (scale, wave::moveBar), grip = lineWidth (scale, wave::handle);
    const int left = pixelOf (s, a, grid.secondsAt (state.loopStart)), right = pixelOf (s, a, grid.secondsAt (state.loopStart + state.loopBeats));
    if (right <= area.getX() || left >= area.getRight()) return;

    canvas.tint (area.withLeft (left).withRight (right), color::on, 0.14f);
    const auto bar = area.withTop (area.getBottom() - height).withLeft (left).withRight (right);
    canvas.fill (bar, color::on);
    for (const int edge : { left, right - line })
    {
        canvas.fill (area.withX (edge).withWidth (line), color::on);
        canvas.fill (area.withX (edge == left ? left : right - grip).withWidth (grip).withHeight (grip), color::on);
    }

    const auto power = std::log2 (state.loopBeats);
    const auto text = std::abs (power - std::round (power)) < 0.001 ? beatsText (juce::roundToInt (power)) : juce::String (state.loopBeats, 2) + " beats";
    const int width = (int) std::ceil (textWidth (text, TextStyle::smallStrong) * scale) + 2;
    if (width + 8 * line < bar.getWidth()) addLabel (bar.withX (juce::jmax (bar.getX(), area.getX()) + lineWidth (scale, 5.0f)).withWidth (width), scale, text, TextStyle::smallStrong, color::ink);
    loopMarks.push_back ({ (bar.toFloat() / scale).getSmallestIntegerContainer().translated (size::laneHeader, 0), lane.deck });
}

void WaveZone::paintSections (PixelCanvas& canvas, const WaveLane::Part& part, const WaveStretch& s, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    // From the analysis itself: while the grid is edited the names stay where they were.
    const auto& analysis = *part.track->analysis;
    if (! analysis.grid.isValid()) return;
    const int line = lineWidth (scale), flag = lineWidth (scale, 13.0f);

    std::vector<double> starts;
    if (const auto state = source.state(); state != nullptr && state->timeline != nullptr)
        for (auto& p : state->timeline->places)
            if (p.track == part.track->id && p.startBeat >= source.snapshot().beat) starts.push_back (p.trackBeatAt (p.startBeat));

    for (auto& section : analysis.sections)
    {
        const auto at = analysis.grid.secondsAt (section.bar * 4.0);
        if (! s.holds (at)) continue;
        const auto name = juce::String (std::string (nameOf (section.kind)));
        const int left = pixelOf (s, a, at), width = (int) std::ceil ((textWidth (name, TextStyle::small) + 8.0f) * scale);
        canvas.fill ({ left, area.getY(), line, area.getHeight() }, color::outlineHover);
        // Where the track is about to begin, the plan says so in the same spot.
        if (std::any_of (starts.begin(), starts.end(), [&] (double b) { return std::abs (b - section.bar * 4.0) < 0.5; })) continue;

        const bool hasCue = std::any_of (part.track->cues.begin(), part.track->cues.end(), [at] (auto& c) { return c.slot >= 0 && std::abs (c.seconds - at) < 0.1; });
        const int from = hasCue ? left + flag : left + line, top = flagTop (s, area, a, left, scale);
        canvas.tint ({ from, top, width, flag }, color::deep, 0.75f);
        addLabel ({ from + lineWidth (scale, 4.0f), top, width, flag }, scale, name.substring (0, 1).toUpperCase() + name.substring (1), TextStyle::small, color::text2);
    }
}

void WaveZone::paintCues (PixelCanvas& canvas, const WaveLane& lane, const WaveLane::Part& part, const WaveStretch& s, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    const int flag = lineWidth (scale, 13.0f);
    const auto toOurs = [scale] (int v) { return juce::roundToInt ((float) v / scale); };

    for (auto& cue : part.track->cues)
    {
        const bool isCarried = drag == Drag::cue && cueSeconds >= 0.0 && lane.deck == dragDeck && cue.slot == dragSlot;
        const double seconds = isCarried ? cueSeconds : cue.seconds;
        if (cue.slot < 0 || ! s.holds (seconds)) continue;
        const auto c = cue.color != 0 ? juce::Colour (0xff000000u | cue.color) : color::cue[(std::size_t) cue.slot % color::cue.size()];
        const int at = pixelOf (s, a, seconds), top = flagTop (s, area, a, at, scale);

        // Where it came from stays to be seen until it is dropped.
        if (isCarried && s.holds (cue.seconds)) canvas.fill ({ pixelOf (s, a, cue.seconds), area.getY(), lineWidth (scale), area.getHeight() }, color::textOff);
        canvas.fill ({ at, area.getY(), lineWidth (scale, 1.5f), area.getHeight() }, c);
        canvas.fill ({ at, top, flag, flag }, c);
        addLabel ({ at + lineWidth (scale, 3.0f), top, flag, flag }, scale, juce::String::charToString ((juce::juce_wchar) ('A' + cue.slot)), TextStyle::smallStrong, color::ink);
        cueMarks.push_back ({ { toOurs (at) + size::laneHeader, toOurs (top), 13, 13 }, lane.deck, cue.slot, s.secondsPerBeat() / a.pixelsPerBeat * scale });
    }
}

void WaveZone::paintMoves (PixelCanvas& canvas, const WaveLane& lane, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    const int line = lineWidth (scale), edge = lineWidth (scale, 2.0f), bar = lineWidth (scale, wave::moveBar);
    const auto& now = source.snapshot();

    // The bar of a loop has the lowest row for itself.
    if (now.decks[(std::size_t) lane.deck].loopBeats > 0.0) area.removeFromBottom (bar);
    const bool isTall = (float) area.getHeight() >= (float) (wave::laneForNames - wave::moveBar) * scale;
    const int rows = isTall ? 2 : 1;
    std::array<int, 2> rowEnds { -1 << 20, -1 << 20 };
    int flagEnd = -1 << 20, hidden = 0, hiddenAt = 0;
    const auto toOurs = [scale] (juce::Rectangle<int> r) { return (r.toFloat() / scale).getSmallestIntegerContainer().translated (size::laneHeader, 0); };

    for (auto move : moves.all())
    {
        const bool isChosen = chosen && *chosen == move, isCarried = carried && *carried == move;
        const auto original = move;
        if (isCarried) { move.startBeat += carriedBeats; move.endBeat += carriedBeats; }
        if (move.deck != lane.deck || move.endBeat < a.toBeat (area.getX()) - 1.0 || move.startBeat > a.toBeat (area.getRight())) continue;
        if (move.isPoint() && move.startBeat < now.beat - 0.05) continue;
        const int left = (int) std::floor (a.toX (move.startBeat) + 0.5), end = (int) std::floor (a.toX (move.endBeat) + 0.5);
        const int text = (int) std::ceil ((textWidth (move.label, TextStyle::small) + 10.0f) * scale);
        const bool isOverridden = lane.isTaken || (move.param && now.isHeld (*move.param));
        const auto body = isOverridden ? color::panel : isChosen || isCarried ? color::agent.interpolatedWith (color::agentDim, 0.5f) : color::agentDim;
        const auto ink = isOverridden ? color::text3 : isChosen || isCarried ? color::text : color::agentText;
        juce::Rectangle<int> place;

        if (move.isPoint())
        {
            canvas.fill ({ left, area.getY(), edge, area.getHeight() }, isOverridden ? color::textOff : color::agent);
            const bool fits = left >= flagEnd + edge;
            place = { left, area.getY() + (fits ? 0 : bar), text, bar };
            if (fits) flagEnd = place.getRight();
        }
        else
        {
            int row = 0;
            while (row < rows && left < rowEnds[(std::size_t) row]) ++row;
            if (row == rows)
            {
                if (hidden++ == 0) hiddenAt = left + edge;
                continue;
            }

            // A short one keeps its true length; its name may run on past it.
            place = { left, area.getBottom() - (row + 1) * bar, end - left, bar };
            rowEnds[(std::size_t) row] = juce::jmax (end, left + text) + edge;
        }

        canvas.fill (place, body);
        canvas.fill (place.withWidth (edge), isOverridden ? color::textOff : color::agent);
        if (isOverridden) for (const int y : { place.getY(), place.getBottom() - line }) canvas.fill (place.withY (y).withHeight (line), color::textOff);

        // The name of a long move stays in view while the move goes by.
        const int labelX = juce::jmax (left, juce::jmin (0, end - text)) + edge + lineWidth (scale, 4.0f);

        if (isTall && ! move.isPoint() && move.param && move.param->index <= (int) engine::DeckParam::high)
            for (int x = juce::jmax (left + text, labelX + text - edge); x < juce::jmin (area.getRight(), end); ++x)
            {
                const auto t = (float) (x - left) / (float) juce::jmax (1, end - left);
                const auto value = juce::jlimit (0.0f, 1.0f, move.from + (move.to - move.from) * t);
                canvas.fill ({ x, place.getBottom() - line - juce::roundToInt (value * (float) (bar - 2 * line)), 1, line }, isOverridden ? color::textOff : color::agent);
            }

        addLabel ({ juce::jmax (labelX, move.isPoint() ? labelX : lineWidth (scale, 5.0f)), place.getY(), text, bar }, scale, move.label, TextStyle::small, ink);
        moveMarks.push_back ({ toOurs (place.withWidth (juce::jmax (place.getWidth(), text))), original });
    }

    if (hidden == 0) return;
    const juce::Rectangle<int> place { hiddenAt, area.getBottom() - (rows + 1) * bar, lineWidth (scale, 20.0f), bar };
    canvas.fill (place, color::agentDim);
    addLabel (place.translated (lineWidth (scale, 4.0f), 0), scale, "+" + juce::String (hidden), TextStyle::small, color::agentText);
}
}
