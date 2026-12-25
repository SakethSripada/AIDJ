#include "WaveZone.h"
#include "ui/wave/WaveMeasures.h"
#include "ui/controls/HoldMark.h"
#include "ui/support/Format.h"
#include "ui/theme/PixelGrid.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"
#include <algorithm>
#include <cmath>

namespace spritz::ui
{
namespace
{
constexpr double nearest = 272.0, farthest = 1.0;       // pixels per beat

juce::Rectangle<int> scaled (juce::Rectangle<int> r, float scale)
{
    const auto x = [scale] (int v) { return juce::roundToInt ((float) v * scale); };
    return juce::Rectangle<int>::leftTopRightBottom (x (r.getX()), x (r.getY()), x (r.getRight()), x (r.getBottom()));
}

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

const BeatGrid* WaveZone::gridOf (int deck, const Track& track) const
{
    if (deck == gridDeck && gridEdit != nullptr) if (const auto& on = source.deck (deck).track; on != nullptr && on->id == track.id) return &gridEdit->grid();
    return track.analysis != nullptr && track.analysis->grid.isValid() ? &track.analysis->grid : nullptr;
}

void WaveZone::editGrid (int deck, GridEdit* edit)
{
    if (drag == Drag::grid) drag = Drag::none;
    gridDeck = deck;
    gridEdit = edit;
    repaint();
}

void WaveZone::follow (int deck, double sinceLast)
{
    const auto& now = source.snapshot();
    const auto& state = now.decks[(std::size_t) deck];
    const auto& track = source.deck (deck).track;
    auto& s = showing[(std::size_t) deck];

    // A wave that comes later than its track, or with a new one, runs in from the left as it was read.
    const auto id = track != nullptr ? track->id : 0;
    const bool has = id != 0 && source.waveform (id) != nullptr, isNew = std::exchange (s.track, id) != id;
    const bool hadOne = std::exchange (s.hasWave, has);
    if (has && (isNew || ! hadOne) && state.isTaken) { s.arrived.jump (0.0); s.arrived.to (1.0, motion::time::travel); }
    s.arrived.step (sinceLast, 0.004);

    // What the plan starts later stands to the right of the playhead. A hand gets it at the playhead.
    if (state.isTaken && ! s.wasTaken && s.waited > 0.0)
    {
        s.slide.jump (s.waited);
        s.slide.to (0.0, motion::time::travel);
    }
    s.wasTaken = state.isTaken;
    s.waited = 0.0;
    if (! state.isTaken && ! state.isPlaying && moves.state() != nullptr && moves.state()->timeline != nullptr)
        for (auto& p : moves.state()->timeline->places)
            if (p.deck == deck && p.startBeat > now.beat && (s.waited <= 0.0 || p.startBeat - now.beat < s.waited)) s.waited = p.startBeat - now.beat;
    s.slide.step (sinceLast, 0.01);
}

/** Whether the last picture still holds. What changes without the music moving, such as gains, shows a little later. */
bool WaveZone::isStill() const
{
    if (drag != Drag::none || gridEdit != nullptr || zoom.isMoving() || ahead.isMoving() || clock - drawnAt > 0.25) return false;
    const auto& now = source.snapshot();
    if (now.beat != drawn.beat || moves.state() != drawnState) return false;
    for (const int d : decks)
    {
        const auto &is = now.decks[(std::size_t) d], &was = drawn.decks[(std::size_t) d];
        const auto& s = showing[(std::size_t) d];
        if (s.arrived.isMoving() || s.slide.isMoving()) return false;
        if (is.track != was.track || is.sourceSeconds != was.sourceSeconds || is.isPlaying != was.isPlaying || is.isTaken != was.isTaken
            || is.loopStart != was.loopStart || is.loopBeats != was.loopBeats) return false;
    }
    return true;
}

void WaveZone::frame (double seconds, double sinceLast)
{
    clock = seconds;
    for (const int d : decks) follow (d, sinceLast);
    zoom.step (sinceLast, 0.01);
    ahead.step (sinceLast, 0.002);
    if (ahead.target() != 0.0 && ! ahead.isMoving() && seconds - lookingSince > 2.0 && ! isMouseButtonDown()) lookAtNow();

    if (drag == Drag::scratch)
    {
        // The hand's way since the last frame, as a speed of the track.
        const double secondsPerPixel = 60.0 / juce::jmax (20.0, source.snapshot().bpm) / zoom.value();
        source.scratch (dragDeck, (float) (-std::exchange (dragged, 0.0) * secondsPerPixel / juce::jmax (0.004, sinceLast)));
    }

    const auto& now = source.snapshot();
    const bool isEmpty = std::none_of (decks.begin(), decks.end(), [&] (int d) { return now.decks[(std::size_t) d].isLoaded; });
    if (isEmpty && now.beat == drawn.beat && drawnAt >= 0.0) drawnAt = seconds;
    if (isStill()) return;
    drawn = now;
    drawnState = moves.state();
    drawnAt = seconds;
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
    loopMarks.clear();

    {
        PixelCanvas canvas (image);
        canvas.fill (canvas.area(), color::ground);
        auto a = axis();
        a.pixelsPerBeat *= scale;
        a.playheadX = std::round ((a.playheadX - size::laneHeader) * scale);

        for (int i = 0; i < (int) decks.size(); ++i) paintLane (canvas, i, a, scale);
        paintRuler (canvas, a, scale);

        const int line = wave::lineWidth (scale, 1.5f), x = (int) (a.toX (source.snapshot().beat) + 0.5);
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
    paintDrop (g);
}

void WaveZone::paintLane (PixelCanvas& canvas, int index, const WaveAxis& a, float scale)
{
    const auto area = scaled (laneArea (index).withX (0), scale);
    const int deck = decks[(std::size_t) index];
    const auto lane = WaveLane::of (source, moves, deck, a.toBeat (area.getX()), a.toBeat (area.getRight()), showing[(std::size_t) deck].slide.value());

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
    if (index == dropLane && dropAnswer.isAllowed) canvas.tint (area, color::deck[(std::size_t) lane.deck], 0.16f);
}

/** The beats of each track where they are heard, so that decks out of time can be seen to be. Where
    there is no track the beats of the set go on. */
void WaveZone::paintGrid (const WaveLane& lane, juce::Rectangle<int> area, const WaveAxis& a, float scale)
{
    const bool isEdited = gridEdit != nullptr && lane.deck == gridDeck;
    const auto beatColor = PixelCanvas::packed (isEdited ? color::outlineHover : color::gridBeat), barColor = PixelCanvas::packed (isEdited ? color::on : color::gridBar);
    const bool showsBeats = a.pixelsPerBeat >= 8.0 * scale;
    const int step = 4 * wave::barStep (a.pixelsPerBeat * 4.0, 24.0 * scale), line = wave::lineWidth (scale);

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
            if (const auto* grid = gridOf (lane.deck, *part.track))
                lines (grid->beatAt (s.startSeconds), grid->beatAt (s.endSeconds), [&] (double b) { return a.toX (s.beatAt (grid->secondsAt (b))); });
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

    if (const auto part = showing[(std::size_t) lane.deck].arrived.value(); part < 1.0)
        for (auto* band : { &columns.low, &columns.mid, &columns.high })
            std::fill (band->begin() + (std::ptrdiff_t) (part * (double) width), band->end(), 0.0f);

    canvas.wave (area, columns, colors, behind);
}

void WaveZone::paintRuler (PixelCanvas& canvas, const WaveAxis& a, float scale)
{
    const auto area = scaled (rulerArea().withX (0), scale);
    canvas.fill (area, color::canvas);
    const int step = wave::barStep (a.pixelsPerBeat * 4.0, 34.0 * scale);
    const int line = wave::lineWidth (scale);

    for (auto bar = (juce::int64) std::floor (a.toBeat (area.getX()) / 4.0 / step) * step; a.toX ((double) bar * 4.0) < area.getRight(); bar += step)
    {
        const int x = (int) std::floor (a.toX ((double) bar * 4.0) + 0.5);
        const bool isPhrase = bar % (8 * step) == 0;
        canvas.fill ({ x, area.getY(), isPhrase ? 2 * line : line, area.getHeight() }, isPhrase ? color::on : color::gridBar);
        const auto number = bar >= 0 ? juce::String (bar + 1) : minus() + juce::String (-bar);
        addLabel ({ x + wave::lineWidth (scale, 5.0f), area.getY(), wave::lineWidth (scale, 40.0f), area.getHeight() }, scale, number, isPhrase ? TextStyle::smallStrong : TextStyle::small, isPhrase ? color::text : color::text3);
    }
}

void WaveZone::paintHeaders (juce::Graphics& g)
{
    const PixelGrid grid (g);
    g.setColour (color::ground);
    g.fillRect (0, 0, size::laneHeader, getHeight());

    // Without a plan everything is held by hands, and a mark for that would say nothing.
    const bool hasPlan = moves.state() != nullptr && moves.state()->plan != nullptr && ! moves.state()->plan->items.empty();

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
        const auto stateArea = isLow ? text.withTrimmedBottom (4) : text.removeFromBottom (22);
        drawText (g, i == dropLane && dropAnswer.isAllowed ? juce::String ("Drop") : lane.state, TextStyle::small, stateArea);
        if (lane.isTaken && hasPlan) drawHoldMark (g, { (float) area.getRight() - 9.0f, (float) stateArea.getCentreY() });

        if (style != Style::stems || isLow) continue;
        g.setColour (color::text3);
        constexpr std::array names { "Voc", "Mel", "Bas", "Dru" };
        for (int s = 0; s < numStems; ++s)
            drawText (g, names[(std::size_t) s], TextStyle::small, area.withTop (area.getY() + area.getHeight() * s / numStems).withBottom (area.getY() + area.getHeight() * (s + 1) / numStems).withTrimmedRight (5), juce::Justification::centredRight);
    }
}

/** Says over the lane what a drop would do, or why it won't be taken. */
void WaveZone::paintDrop (juce::Graphics& g)
{
    if (dropLane < 0 || dropLane >= (int) decks.size() || dropAnswer.text.isEmpty()) return;
    const auto lane = laneArea (dropLane);
    const int width = juce::roundToInt (textWidth (dropAnswer.text, TextStyle::strong)) + 24;
    const auto place = lane.withSizeKeepingCentre (width, 24);
    drawFloating (g, place.toFloat(), color::menu, size::radiusControl);
    g.setColour (dropAnswer.isAllowed ? color::text : color::warning);
    drawText (g, dropAnswer.text, TextStyle::strong, place, juce::Justification::centred);
}
}
