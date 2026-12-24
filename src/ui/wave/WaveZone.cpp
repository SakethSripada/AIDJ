#include "WaveZone.h"
#include "ui/support/Format.h"
#include "ui/theme/PixelGrid.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include <algorithm>
#include <cmath>

namespace aidj::ui
{
namespace
{
constexpr double nearest = 272.0, farthest = 1.0;       // pixels per beat
constexpr int laneForNames = 80, moveBar = 13, handle = 9;

juce::Rectangle<int> scaled (juce::Rectangle<int> r, float scale)
{
    const auto x = [scale] (int v) { return juce::roundToInt ((float) v * scale); };
    return juce::Rectangle<int>::leftTopRightBottom (x (r.getX()), x (r.getY()), x (r.getRight()), x (r.getBottom()));
}

/** Lines are whole pixels of the screen, and one of ours or more. */
int lineWidth (float scale, float wanted = 1.0f)    { return juce::jmax (1, juce::roundToInt (wanted * scale)); }

WaveColors::Set colorsOf (WaveZone::Style style, int deck, bool isAhead)
{
    auto low = color::waveLow, mid = color::waveMid, high = color::waveHigh;

    if (style == WaveZone::Style::deckColor)
    {
        const auto c = color::deck[(std::size_t) deck];
        low = c.interpolatedWith (color::deep, 0.45f);
        mid = c;
        high = c.interpolatedWith (juce::Colours::white, 0.6f);
    }

    // What isn't sounding yet stands back.
    const auto shown = [isAhead] (juce::Colour c) { return PixelCanvas::packed (isAhead ? c.interpolatedWith (color::deep, 0.38f) : c); };
    return { shown (low), shown (mid), shown (high) };
}

/** Every how many bars there is room for a number. */
int barStep (double pixelsPerBar, double wanted)
{
    int step = 1;
    while (pixelsPerBar * step < wanted) step *= 2;
    return step;
}
}

WaveZone::WaveZone (Source& s, const PlannedMoves& m) : source (s), moves (m), decks { 0, 1 }
{
    setOpaque (true);
    setTitle ("Waveforms");
}

void WaveZone::setLanes (std::vector<int> d)
{
    if (d == decks) return;
    decks = std::move (d);
    repaint();
}

void WaveZone::setStyle (Style s)       { if (std::exchange (style, s) != s) repaint(); }
double WaveZone::limitZoom (double z) const         { return juce::jlimit (farthest, nearest, z); }
void WaveZone::zoomBy (double factor)   { zoom.to (limitZoom (zoom.target() * factor), motion::time::wheel); repaint(); }

void WaveZone::lookAt (double setBeat)
{
    ahead.to (setBeat - source.snapshot().beat, motion::time::travel);
    lookingSince = clock;
    repaint();
}

void WaveZone::lookAtNow()              { ahead.to (0.0, motion::time::travel); repaint(); }

juce::Rectangle<int> WaveZone::rulerArea() const
{
    const int above = juce::jmax (1, (int) decks.size() + 1) / 2;
    const int lane = (getHeight() - rulerHeight) / juce::jmax (1, (int) decks.size());
    return { size::laneHeader, above * lane, getWidth() - size::laneHeader, rulerHeight };
}

juce::Rectangle<int> WaveZone::laneArea (int index) const
{
    const int count = juce::jmax (1, (int) decks.size()), above = (count + 1) / 2, lane = (getHeight() - rulerHeight) / count;
    const bool isAbove = index < above, touchesNext = index + 1 < count && index + 1 != above;
    return { size::laneHeader, index * lane + (isAbove ? 0 : rulerHeight), getWidth() - size::laneHeader, lane - (touchesNext ? 1 : 0) };
}

WaveAxis WaveZone::axis() const
{
    return { source.snapshot().beat + ahead.value(), zoom.value(), size::laneHeader + std::round (playheadPart * (getWidth() - size::laneHeader)) };
}

int WaveZone::laneAt (int y) const
{
    for (int i = 0; i < (int) decks.size(); ++i)
        if (laneArea (i).withX (0).withWidth (getWidth()).contains (1, y)) return i;
    return -1;
}

void WaveZone::frame (double seconds, double sinceLast)
{
    clock = seconds;
    zoom.step (sinceLast, 0.01);
    ahead.step (sinceLast, 0.002);
    if (ahead.target() != 0.0 && ! ahead.isMoving() && seconds - lookingSince > 2.0 && ! isMouseButtonDown()) lookAtNow();

    if (drag == Drag::scratch)
    {
        // The hand's way since the last frame, as a speed of the track.
        const double secondsPerPixel = 60.0 / juce::jmax (20.0, source.snapshot().bpm) / zoom.value();
        source.scratch (dragDeck, (float) (-std::exchange (dragged, 0.0) * secondsPerPixel / juce::jmax (0.004, sinceLast)));
    }

    repaint();
}

//==============================================================================
void WaveZone::addLabel (juce::Rectangle<int> area, float scale, juce::String text, TextStyle s, juce::Colour c)
{
    const auto toOurs = [scale] (int v) { return juce::roundToInt ((float) v / scale); };
    labels.push_back ({ { toOurs (area.getX()) + size::laneHeader, toOurs (area.getY()), toOurs (area.getWidth()), toOurs (area.getHeight()) }, std::move (text), s, c });
}

void WaveZone::paint (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const auto scale = grid.scale();
    const auto area = getLocalBounds().withTrimmedLeft (size::laneHeader);
    if (area.isEmpty()) return g.fillAll (color::deep);
    const int width = grid.count ((float) area.getWidth()), height = grid.count ((float) area.getHeight());

    if (image.isNull() || image.getWidth() != width || image.getHeight() != height)
        image = juce::Image (juce::Image::ARGB, width, height, false, *g.getInternalContext().getPreferredImageTypeForTemporaryImages());

    labels.clear();
    moveMarks.clear();
    cueMarks.clear();

    {
        PixelCanvas canvas (image);
        canvas.fill (canvas.area(), color::ground);
        auto a = axis();
        a.pixelsPerBeat *= scale;
        a.playheadX = std::round ((a.playheadX - size::laneHeader) * scale);

        for (int i = 0; i < (int) decks.size(); ++i) paintLane (canvas, i, a, scale);
        paintRuler (canvas, a, scale);

        const int line = lineWidth (scale, 1.5f), x = (int) (a.toX (source.snapshot().beat) + 0.5);
        canvas.fill ({ x - line / 2, 0, line, height }, color::playhead);
    }

    copyImage (g, grid, image, area.getTopLeft().toFloat());

    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (area);
        for (auto& l : labels)
        {
            g.setColour (l.color);
            drawText (g, l.text, l.style, l.area);
        }
    }

    paintHeaders (g);
}

void WaveZone::paintLane (PixelCanvas& canvas, int index, const WaveAxis& a, float scale)
{
    const auto area = scaled (laneArea (index).withX (0), scale);
    const auto lane = WaveLane::of (source, moves, decks[(std::size_t) index], a.toBeat (area.getX()), a.toBeat (area.getRight()));

    behind.assign ((std::size_t) area.getRight(), PixelCanvas::packed (color::deep));
    paintGrid (lane, area, a, scale);

    if (style == Style::stems)
    {
        constexpr std::array order { Stem::vocals, Stem::melody, Stem::bass, Stem::drums };
        for (int i = 0; i < numStems; ++i)
            paintWave (canvas, lane, area.withTop (area.getY() + area.getHeight() * i / numStems).withBottom (area.getY() + area.getHeight() * (i + 1) / numStems), a, (int) order[(std::size_t) i]);
    }
    else
        paintWave (canvas, lane, area, a, -1);

    paintMarks (canvas, lane, area, a, scale);
    paintMoves (canvas, lane, area, a, scale);
    if (index == dropLane) canvas.tint (area, color::deck[(std::size_t) lane.deck], 0.16f);
}

/** The beats of each track where they are heard, so that decks out of time can be seen to be. Where
    there is no track the beats of the set go on. */
void WaveZone::paintGrid (const WaveLane& lane, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    const auto beatColor = PixelCanvas::packed (color::gridBeat), barColor = PixelCanvas::packed (color::gridBar);
    const bool showsBeats = a.pixelsPerBeat >= 8.0 * scale;
    const int step = 4 * barStep (a.pixelsPerBeat * 4.0, 24.0 * scale), line = lineWidth (scale);

    const auto mark = [&] (double x, bool isBar)
    {
        const int at = (int) std::floor (x + 0.5);
        for (int i = juce::jmax (0, at); i < juce::jmin (area.getRight(), at + line); ++i) behind[(std::size_t) i] = isBar ? barColor : beatColor;
    };

    const auto lines = [&] (double fromBeat, double toBeat, auto&& place)
    {
        for (auto beat = (juce::int64) std::ceil (fromBeat - 1.0e-6); (double) beat < toBeat; ++beat)
        {
            const bool isBar = beat % step == 0;
            if (isBar || (showsBeats && (beat % 4 != 0 || step == 4))) mark (place ((double) beat), isBar);
        }
    };

    double covered = a.toBeat (area.getX());
    const double end = a.toBeat (area.getRight());
    const auto ofSet = [&] (double from, double to) { if (to > from) lines (from, to, [&] (double b) { return a.toX (b); }); };

    for (auto& part : lane.parts)
        for (auto& s : part.stretches)
        {
            ofSet (covered, s.startBeat);
            covered = juce::jmax (covered, s.endBeat);
            if (part.track->analysis == nullptr || ! part.track->analysis->grid.isValid()) continue;
            const auto& grid = part.track->analysis->grid;
            lines (grid.beatAt (s.startSeconds), grid.beatAt (s.endSeconds), [&] (double b) { return a.toX (s.beatAt (grid.secondsAt (b))); });
        }

    ofSet (covered, end);
}

void WaveZone::paintWave (PixelCanvas& canvas, const WaveLane& lane, juce::Rectangle<int> area, const WaveAxis& a, int stem)
{
    const auto width = (std::size_t) area.getRight();
    columns.clear (width);
    colors.resize (width);

    for (auto& part : lane.parts)
    {
        const auto wave = source.waveform (part.track->id);
        if (wave == nullptr) continue;

        for (auto& s : part.stretches)
        {
            const int first = (int) std::floor (a.toX (s.startBeat) + 0.5), last = (int) std::floor (a.toX (s.endBeat) + 0.5);
            const double secondsPerPixel = s.secondsPerBeat() / a.pixelsPerBeat;
            const double start = s.secondsAt (a.toBeat (first));
            colors.fill (first, last - first, colorsOf (style, lane.deck, s.isAhead));

            // Planned moves of the equalizer and of stems are in the picture before they are heard. They
            // are looked up every few pixels, which is finer than anyone can see on a ramp.
            const int piece = s.item != 0 && moves.changesSound (s.item) && ! lane.isTaken ? 12 : last - first;
            for (int x = first; x < last; x += piece)
            {
                if (x + piece <= 0) continue;
                if (x >= area.getRight()) break;
                const auto beat = a.toBeat (x + piece / 2.0);
                const auto gains = s.item != 0 && ! lane.isTaken ? moves.soundAt (s.item, beat, lane.gains) : lane.gains;
                columns.add (*wave, x, juce::jmin (piece, last - x), start + (x - first) * secondsPerPixel, secondsPerPixel, gains, stem);
            }
        }
    }

    canvas.wave (area, columns, colors, behind);
}

void WaveZone::paintMarks (PixelCanvas& canvas, const WaveLane& lane, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    const int line = lineWidth (scale), tick = lineWidth (scale, 5.0f), flag = lineWidth (scale, 13.0f);
    const bool showsNames = (float) area.getHeight() >= laneForNames * scale;
    const auto& state = source.snapshot().decks[(std::size_t) lane.deck];
    const int barsBetween = barStep (a.pixelsPerBeat * 4.0, 24.0 * scale);

    const auto flagTop = [&] (const WaveStretch& s, int at)
    {
        const bool isBelowStart = s.isAhead && std::abs (a.toX (s.startBeat) - at) < 40.0 * scale;
        return area.getY() + (isBelowStart ? lineWidth (scale, moveBar) : 0);
    };

    for (auto& part : lane.parts)
    {
        const auto* analysis = part.track->analysis.get();
        const bool hasGrid = analysis != nullptr && analysis->grid.isValid();

        for (auto& s : part.stretches)
        {
            const auto x = [&] (double seconds) { return (int) std::floor (a.toX (s.beatAt (seconds)) + 0.5); };

            if (hasGrid)
            {
                const auto& grid = analysis->grid;

                if (state.loopBeats > 0.0 && (lane.isTaken || ! s.isAhead) && lane.parts.size() == 1)
                {
                    const int left = x (grid.secondsAt (state.loopStart)), right = x (grid.secondsAt (state.loopStart + state.loopBeats));
                    if (right > area.getX() && left < area.getRight())
                    {
                        canvas.tint (area.withLeft (left).withRight (right), color::on, 0.14f);
                        for (const int edge : { left, right - line })
                        {
                            canvas.fill (area.withX (edge).withWidth (line), color::on);
                            canvas.fill (juce::Rectangle<int> (lineWidth (scale, handle), lineWidth (scale, handle)).withX (edge == left ? edge : edge + line - lineWidth (scale, handle)).withY (area.getY()), color::on);
                        }
                    }
                }

                // Ticks at both edges in front of the wave say where the bars are when it is loud.
                for (auto bar = (juce::int64) std::ceil (grid.beatAt (s.startSeconds) / 4.0 - 1.0e-6); (double) bar * 4.0 < grid.beatAt (s.endSeconds); ++bar)
                {
                    if (bar % barsBetween != 0) continue;
                    const int at = x (grid.secondsAt ((double) bar * 4.0));
                    for (const int y : { area.getY(), area.getBottom() - tick }) canvas.fill ({ at, y, line, tick }, color::rail);
                }

                if (showsNames)
                    for (auto& section : analysis->sections)
                    {
                        const auto at = grid.secondsAt (section.bar * 4.0);
                        if (! s.holds (at)) continue;
                        const auto name = juce::String (std::string (nameOf (section.kind)));
                        const int left = x (at), width = (int) std::ceil ((textWidth (name, TextStyle::small) + 8.0f) * scale);
                        canvas.fill ({ left, area.getY(), line, area.getHeight() }, color::outlineHover);

                        // Beside the flag of a cue there, and below the name of the move that starts the track.
                        const bool hasCue = std::any_of (part.track->cues.begin(), part.track->cues.end(), [at] (auto& c) { return c.slot >= 0 && std::abs (c.seconds - at) < 0.1; });
                        const int from = hasCue ? left + flag : left + line, top = flagTop (s, left);
                        canvas.tint ({ from, top, width, flag }, color::deep, 0.75f);
                        addLabel ({ from + lineWidth (scale, 4.0f), top, width, flag }, scale, name.substring (0, 1).toUpperCase() + name.substring (1), TextStyle::small, color::text2);
                    }
            }

            for (auto& cue : part.track->cues)
            {
                if (cue.slot < 0 || ! s.holds (cue.seconds)) continue;
                const auto c = cue.color != 0 ? juce::Colour (0xff000000u | cue.color) : color::cue[(std::size_t) cue.slot % color::cue.size()];
                const int at = x (cue.seconds), top = flagTop (s, at);
                canvas.fill ({ at, area.getY(), lineWidth (scale, 1.5f), area.getHeight() }, c);
                canvas.fill ({ at, top, flag, flag }, c);
                const auto letter = juce::String::charToString ((juce::juce_wchar) ('A' + cue.slot));
                addLabel ({ at + lineWidth (scale, 3.0f), top, flag, flag }, scale, letter, TextStyle::smallStrong, color::ink);

                const juce::Rectangle<int> place { juce::roundToInt ((float) at / scale) + size::laneHeader, juce::roundToInt ((float) top / scale), 13, 13 };
                cueMarks.push_back ({ place, lane.deck, cue.slot, s.secondsPerBeat() / a.pixelsPerBeat * scale });
            }
        }
    }
}

void WaveZone::paintMoves (PixelCanvas& canvas, const WaveLane& lane, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    const int line = lineWidth (scale), edge = lineWidth (scale, 2.0f), bar = lineWidth (scale, moveBar);
    const bool isTall = (float) area.getHeight() >= laneForNames * scale;
    const int rows = isTall ? 2 : 1;
    std::array<int, 2> rowEnds { -1 << 20, -1 << 20 };
    int flagEnd = -1 << 20, hidden = 0, hiddenAt = 0;
    const auto& now = source.snapshot();
    const auto toOurs = [scale] (juce::Rectangle<int> r) { return (r.toFloat() / scale).getSmallestIntegerContainer().translated (size::laneHeader, 0); };

    const auto finishHidden = [&]
    {
        const auto count = juce::String (hidden);
        if (std::exchange (hidden, 0) == 0) return;
        const juce::Rectangle<int> place { hiddenAt, area.getBottom() - (rows + 1) * bar, lineWidth (scale, 20.0f), bar };
        canvas.fill (place, color::agentDim);
        addLabel (place.translated (lineWidth (scale, 4.0f), 0), scale, "+" + count, TextStyle::small, color::agentText);
    };

    for (auto& move : moves.all())
    {
        if (move.deck != lane.deck || move.endBeat < a.toBeat (area.getX()) - 1.0 || move.startBeat > a.toBeat (area.getRight())) continue;
        if (move.isPoint() && move.startBeat < now.beat - 0.05) continue;
        const int left = (int) std::floor (a.toX (move.startBeat) + 0.5), end = (int) std::floor (a.toX (move.endBeat) + 0.5);
        const int text = (int) std::ceil ((textWidth (move.label, TextStyle::small) + 10.0f) * scale);
        const bool isOverridden = lane.isTaken || (move.param && now.isHeld (*move.param));
        const auto body = isOverridden ? color::panel : color::agentDim;
        const auto ink = isOverridden ? color::text3 : color::agentText;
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

        if (isTall && ! move.isPoint() && move.param && move.param->index <= (int) engine::DeckParam::high)
            for (int x = juce::jmax (0, left + text); x < juce::jmin (area.getRight(), end); ++x)
            {
                const auto t = (float) (x - left) / (float) juce::jmax (1, end - left);
                const auto value = juce::jlimit (0.0f, 1.0f, move.from + (move.to - move.from) * t);
                canvas.fill ({ x, place.getBottom() - line - juce::roundToInt (value * (float) (bar - 2 * line)), 1, line }, isOverridden ? color::textOff : color::agent);
            }

        // The name of a long move stays in view while the move goes by.
        const int labelX = juce::jmax (left, juce::jmin (0, end - text)) + edge + lineWidth (scale, 4.0f);
        addLabel ({ juce::jmax (labelX, move.isPoint() ? labelX : lineWidth (scale, 5.0f)), place.getY(), text, bar }, scale, move.label, TextStyle::small, ink);
        moveMarks.push_back ({ toOurs (place.withWidth (juce::jmax (place.getWidth(), text))), move });
    }

    finishHidden();
}

void WaveZone::paintRuler (PixelCanvas& canvas, const WaveAxis& a, float scale)
{
    const auto area = scaled (rulerArea().withX (0), scale);
    canvas.fill (area, color::canvas);
    const int step = barStep (a.pixelsPerBeat * 4.0, 34.0 * scale);
    const int line = lineWidth (scale);

    for (auto bar = (juce::int64) std::floor (a.toBeat (area.getX()) / 4.0 / step) * step; a.toX ((double) bar * 4.0) < area.getRight(); bar += step)
    {
        const int x = (int) std::floor (a.toX ((double) bar * 4.0) + 0.5);
        const bool isPhrase = bar % (8 * step) == 0;
        canvas.fill ({ x, area.getY(), isPhrase ? 2 * line : line, area.getHeight() }, isPhrase ? color::on : color::gridBar);
        const auto number = bar >= 0 ? juce::String (bar + 1) : minus() + juce::String (-bar);
        addLabel ({ x + lineWidth (scale, 5.0f), area.getY(), lineWidth (scale, 40.0f), area.getHeight() }, scale, number, isPhrase ? TextStyle::smallStrong : TextStyle::small, isPhrase ? color::text : color::text3);
    }
}

void WaveZone::paintHeaders (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.setColour (color::ground);
    g.fillRect (0, 0, size::laneHeader, getHeight());

    for (int i = 0; i < (int) decks.size(); ++i)
    {
        const int deck = decks[(std::size_t) i];
        const auto area = laneArea (i).withX (0).withWidth (size::laneHeader);
        const auto lane = WaveLane::of (source, moves, deck, 0.0, 0.0);
        g.setColour (color::panel);
        g.fillRect (area);
        g.setColour (color::deck[(std::size_t) deck]);
        g.fillRect (area.withWidth (3));
        g.setColour (lane.state == "Empty" ? color::text3 : color::text);
        auto text = area.withTrimmedLeft (12);
        const bool isLow = area.getHeight() < 60;
        drawText (g, juce::String (deck + 1), TextStyle::title, text.removeFromTop (isLow ? area.getHeight() / 2 : 26));
        g.setColour (lane.isTaken ? color::on : lane.isSounding ? color::text2 : color::text3);
        drawText (g, lane.state, TextStyle::small, isLow ? text.withTrimmedBottom (4) : text.removeFromBottom (22));

        if (style != Style::stems || isLow) continue;
        g.setColour (color::text3);
        constexpr std::array names { "Voc", "Mel", "Bas", "Dru" };
        for (int s = 0; s < numStems; ++s)
            drawText (g, names[(std::size_t) s], TextStyle::small, area.withTop (area.getY() + area.getHeight() * s / numStems).withBottom (area.getY() + area.getHeight() * (s + 1) / numStems).withTrimmedRight (5), juce::Justification::centredRight);
    }
}
}
