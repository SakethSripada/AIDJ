#include "MixPicture.h"
#include "control/picture/Canvas.h"
#include "control/script/Values.h"
#include "plan/Notation.h"
#include "plan/Words.h"
#include <algorithm>
#include <cmath>

namespace aidj::control
{
using namespace plan;

namespace
{
constexpr Color paper { 255, 255, 255 }, ink { 25, 28, 34 }, gray { 120, 126, 136 }, pale { 226, 229, 234 }, inMix { 244, 246, 250 }, red { 210, 30, 40 }, violet { 110, 60, 190 };
constexpr std::array<Color, numStems> stemColors { Color { 214, 120, 10 }, Color { 30, 100, 220 }, Color { 20, 145, 90 }, Color { 200, 40, 140 } };
constexpr Color outColor { 60, 70, 90 }, inColor { 0, 120, 130 };

constexpr int pictureWidth = 1000, left = 150, right = 20, plotWidth = pictureWidth - left - right;
constexpr int stemRow = 20, laneRow = 34, energyHeight = 60;
constexpr std::size_t mostLanes = 10, mostFindings = 5;

struct LaneRow { std::string name; const Curve* curve; const engine::ParamInfo* info; Color color; };

/** A gain, 1 if no lane moves it. */
double gainOf (const std::vector<Lane>& lanes, std::string_view name, double bar)
{
    for (auto& l : lanes) if (printedLaneName (l.param) == name) return l.curve.valueAt (bar);
    return 1;
}

/** How high a value is drawn, from 0 to 1. Gains by level down to -36 dB, frequencies by octaves. */
double heightOf (float value, const engine::ParamInfo& info)
{
    using Unit = engine::ParamInfo::Unit;
    if (info.unit == Unit::gain)    return std::clamp ((value > 0 ? 20 * std::log10 (value) + 36.0 : 0) / 42.0, 0.0, 1.0);
    if (info.unit == Unit::hertz)   return std::clamp (std::log2 (std::max (20.0f, value) / 20.0) / 10, 0.0, 1.0);
    return info.max > info.min ? std::clamp ((double) (value - info.min) / (info.max - info.min), 0.0, 1.0) : 0;
}

/** Everything is drawn over the same bars, so the axis is in one place. */
struct Chart
{
    Canvas canvas;
    double first, last;                         // bars of the mix, from 0
    int y = 0;

    double x (double bar) const         { return left + (std::clamp (bar, first, last) - first) / (last - first) * plotWidth; }

    void label (int top, const std::string& name, Color c, int scale = 2)
    {
        canvas.text (std::max (4, left - 8 - Canvas::widthOf (name, scale)), top, name, c, scale);
    }
};

void drawAxis (Chart& c, const Mix& mix, int bottom)
{
    c.canvas.fill ((int) c.x (0), c.y + 16, (int) (c.x (mix.bars) - c.x (0)), bottom - c.y - 16, inMix);
    const int step = c.last - c.first > 80 ? 16 : c.last - c.first > 28 ? 8 : 4;

    for (int bar = (int) std::ceil (c.first / 4) * 4; bar <= c.last; bar += 4)
    {
        const bool hasNumber = bar % step == 0;
        const int x = (int) c.x (bar);
        c.canvas.fill (x, c.y + 16, 1, bottom - c.y - 16, hasNumber ? Color { 190, 195, 203 } : pale);
        if (! hasNumber || bar >= c.last) continue;
        const auto text = std::to_string (bar + 1);
        c.canvas.text (x - Canvas::widthOf (text) / 2 + 1, c.y, text, gray);
    }

    c.label (c.y, "bar of mix", gray);
}

void drawStems (Chart& c, const Track* track, const Timeline::Place* place, double mixBeat, const std::vector<Lane>& lanes, const Mix& mix, bool isOut, const std::string& name)
{
    c.label (c.y + 2, name + (isOut ? " (out)" : " (in)"), isOut ? outColor : inColor);
    c.y += 20;
    const auto* analysis = track != nullptr ? track->analysis.get() : nullptr;

    for (int stem = 0; stem < numStems; ++stem, c.y += stemRow)
    {
        const auto color = stemColors[(std::size_t) stem];
        c.label (c.y + 3, std::string (stemNames[(std::size_t) stem]), color);
        c.canvas.fill (left, c.y + stemRow - 1, plotWidth, 1, pale);
        if (analysis == nullptr || place == nullptr) continue;

        // Four steps in a bar, since many lanes move in the last beat.
        for (double bar = std::floor (c.first); bar < c.last; bar += 0.25)
        {
            const auto beat = mixBeat + (bar + 0.125) * 4;
            if (beat < place->startBeat || beat >= place->endBeat) continue;
            const auto trackBar = (int) std::floor (place->trackBeatAt (beat) / 4);
            if (trackBar < 0 || trackBar >= (int) analysis->stemActivity.size()) continue;
            const auto& levels = analysis->stemActivity[(std::size_t) trackBar];

            double gain = 1;
            if (bar >= 0 && bar < mix.bars)
            {
                gain = gainOf (lanes, "vol", bar + 0.125) * gainOf (lanes, stemNames[(std::size_t) stem], bar + 0.125);
                if (stem == (int) Stem::bass)                                   gain *= gainOf (lanes, "low", bar + 0.125);
                if (stem == (int) Stem::melody || stem == (int) Stem::vocals)   gain *= gainOf (lanes, "mid", bar + 0.125);
            }

            const auto level = levels.size() > (std::size_t) stem ? levels[(std::size_t) stem] * gain : 0;
            const auto height = (int) std::lround (std::clamp (level, 0.0, 1.0) * (stemRow - 4));
            const auto x = (int) c.x (bar);
            c.canvas.fill (x, c.y + stemRow - 2 - height, (int) c.x (bar + 0.25) - x, height, color);
        }
    }

    c.y += 6;
}

void drawLane (Chart& c, const LaneRow& row, const Mix& mix)
{
    c.label (c.y + 10, row.name, row.color);
    c.canvas.fill (left, c.y + laneRow - 2, plotWidth, 1, pale);
    const auto top = c.y + 4, height = laneRow - 8;
    const auto place = [&] (float value) { return top + height * (1 - heightOf (value, *row.info)); };

    double lastX = c.x (0), lastY = place (row.curve->valueAt (0, row.info->unit));
    std::string shown;
    int freeFrom = 0;

    for (double bar = 0; bar <= mix.bars + 1.0e-9; bar += 1.0 / 16)
    {
        const auto value = row.curve->valueAt (std::min (bar, mix.bars), row.info->unit);
        const auto x = c.x (bar), y = place (value);
        c.canvas.line (lastX, lastY, x, y, row.color, 2.5);
        lastX = x;
        lastY = y;
    }

    // Its values in words, where it arrives at them and there is room.
    const auto write = [&] (double bar, float value)
    {
        const auto text = printValue (value, *row.info);
        const auto x = std::max (left + 2, (int) c.x (bar) + 4);
        if (text == shown || x < freeFrom || x + Canvas::widthOf (text) > pictureWidth) return;
        const auto y = place (value);
        c.canvas.text (x, (int) (y < c.y + laneRow / 2.0 ? y + 5 : y - 17), text, row.color);
        shown = text;
        freeFrom = x + Canvas::widthOf (text) + 10;
    };

    write (0, row.curve->first);
    for (auto& s : row.curve->steps) write (s.endBar, s.value);
    c.y += laneRow;
}

void drawEnergy (Chart& c, const critic::Audition& a)
{
    c.label (c.y + 4, "energy", violet);
    c.label (c.y + 22, "as heard", gray);
    c.label (c.y + 40, "1 to 10", gray);
    c.canvas.fill (left, c.y + energyHeight - 1, plotWidth, 1, gray);

    for (std::size_t i = 0; i < a.report.energyPerBar.size(); ++i)
    {
        const auto bar = a.firstBar + (double) i;
        if (bar < c.first - 1.0e-6 || bar >= c.last) continue;
        const auto energy = a.report.energyPerBar[i];
        const auto height = (int) std::lround (std::clamp (energy / 10.0f, 0.0f, 1.0f) * (energyHeight - 14));
        const auto x = (int) c.x (bar);
        c.canvas.fill (x + 1, c.y + energyHeight - 1 - height, std::max (1, (int) c.x (bar + 1) - x - 1), height, between (paper, violet, 0.55));
        if ((int) std::lround (bar) % 8 == 0) c.canvas.text (x + 2, c.y + energyHeight - 13 - height, std::to_string ((int) std::lround (energy)), violet, 1);
    }

    c.y += energyHeight + 8;
}
}

std::string mixPicture (const SetPlan& plan, const critic::Audition& audition, const TrackSource& tracks)
{
    const auto* mix = plan.mix (audition.report.mix);
    if (mix == nullptr) return {};
    const auto *from = plan.item (mix->from), *to = plan.item (mix->to);
    if (from == nullptr || to == nullptr) return {};

    const auto* timeline = audition.timeline.get();
    const auto* span = timeline != nullptr ? timeline->findMix (mix->id) : nullptr;
    const auto mixBeat = span != nullptr ? span->startBeat : 0;

    std::vector<LaneRow> rows;
    const auto collect = [&] (const std::vector<Lane>& lanes, const std::string& prefix, Color color)
    {
        for (auto& l : lanes)
            if (const auto* info = findLaneInfo (l.param); info != nullptr && ! l.curve.steps.empty() && rows.size() < mostLanes)
                rows.push_back ({ prefix + std::string (printedLaneName (l.param)), &l.curve, info, color });
    };
    collect (mix->outLanes, "out.", outColor);
    collect (mix->inLanes, "in.", inColor);

    std::vector<const critic::Finding*> findings;
    for (auto& f : audition.report.findings)
        if (f.level != critic::Finding::Level::fine && findings.size() < mostFindings) findings.push_back (&f);

    const int stems = 2 * (26 + numStems * stemRow), plotTop = 34;
    const int plotBottom = plotTop + 24 + stems + (int) rows.size() * laneRow + 8 + energyHeight;
    Chart c { Canvas (pictureWidth, plotBottom + 22 + std::max (1, (int) findings.size()) * 18, paper),
              std::min (0.0, audition.firstBar), mix->bars + 8 };

    c.canvas.text (8, 8, refOf ('x', mix->id) + ": " + refOf ('i', from->id) + " bar " + printBar (mix->atBar) + " to " + refOf ('i', to->id) + " bar " + printBar (mix->inBar) + ", "
                             + printBars (mix->bars) + " bars" + (mix->style.empty() ? "" : ", " + mix->style) + ", score " + std::to_string ((int) std::lround (audition.report.score)), ink);

    c.y = plotTop;
    drawAxis (c, *mix, plotBottom);

    // Behind everything else, so that they mark bars and cover nothing.
    for (auto* f : findings)
    {
        const auto start = c.x (f->startBar), end = std::max (c.x (std::max (f->endBar, f->startBar)), start + 3);
        c.canvas.fill ((int) start, plotTop + 16, (int) (end - start), plotBottom - plotTop - 16, red, f->isIntended ? 0.06 : 0.16);
    }

    c.y = plotTop + 24;
    drawStems (c, tracks.find (from->track).get(), timeline != nullptr ? timeline->find (from->id) : nullptr, mixBeat, mix->outLanes, *mix, true, refOf ('i', from->id));
    drawStems (c, tracks.find (to->track).get(), timeline != nullptr ? timeline->find (to->id) : nullptr, mixBeat, mix->inLanes, *mix, false, refOf ('i', to->id));
    for (auto& row : rows) drawLane (c, row, *mix);
    c.y += 8;
    drawEnergy (c, audition);

    const auto change = (int) c.x (mix->switchBar);
    c.canvas.fill (change - 1, plotTop + 16, 2, plotBottom - plotTop - 16, ink);
    c.canvas.text (std::min (change + 4, pictureWidth - 80), plotTop + 18, "switch", ink);

    c.y = plotBottom + 14;
    if (findings.empty()) c.canvas.text (8, c.y, "nothing wrong was found", gray);
    for (auto* f : findings)
    {
        c.canvas.text (8, c.y, ("bar " + printBar (std::floor (f->startBar)) + ": " + f->id + (f->isIntended ? " (intended)" : "") + ", " + f->text).substr (0, 81), f->isIntended ? gray : red);
        c.y += 18;
    }

    return c.canvas.png();
}
}
