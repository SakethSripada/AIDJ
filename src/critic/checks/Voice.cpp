#include "critic/checks/Checks.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
constexpr double step = 1.0 / Voices::cellsPerBeat;
constexpr double covered = 15.8;                // 12 dB: quieter than that it is part of the background

double beatOf (const Evidence& e, std::size_t cell)     { return e.scene.firstBeat + (double) cell * step; }
double secondsPerBeat (const Evidence& e, double beat)  { return 60 / e.scene.tempo().bpmAt (e.scene.tempo().frameAt (e.scene.start + beat)); }

std::string laneFor (const Voices::Side& s, const char* side)       { return std::string (side) + (s.isCertain ? ".vocals" : ".mid"); }

/** A line that was cut off, or that starts in the middle. */
struct Cut
{
    double beat = 0, seconds = 0;               // of the line that is missing
    bool isEntry = false, isAnswered = false;   // somebody else sings on
};

/** How much of a line is missing on one side of a cell, up to the next breath. */
double missing (const Voices::Side& s, std::size_t cell, int direction)
{
    int cells = 0, pause = 0;
    for (auto i = (std::ptrdiff_t) cell; i >= 0 && i < (std::ptrdiff_t) s.sung.size() && pause < 2; i += direction)
    {
        if (s.sung[(std::size_t) i] > 0) { cells += 1 + pause; pause = 0; }
        else ++pause;
    }
    return cells * step;
}

/** The first line after a pause. */
std::optional<double> nextLine (const Evidence& e, const Voices::Side& s, double beat)
{
    int pause = 0;
    for (auto cell = (std::size_t) std::max (0.0, (beat - e.scene.firstBeat) / step); cell < s.sung.size(); ++cell)
    {
        if (s.sung[cell] > 0 && pause >= 2) return beatOf (e, cell);
        pause = s.sung[cell] > 0 ? 0 : pause + 1;
    }
    return {};
}

std::optional<Cut> worstCut (const Evidence& e, const Side& side, const Voices::Side& voice, const Voices::Side& other, bool isEntry)
{
    std::optional<Cut> worst;
    const auto n = (std::ptrdiff_t) voice.sung.size();

    for (std::ptrdiff_t i = 4; i + 4 < n; ++i)
    {
        const double beat = beatOf (e, (std::size_t) i);
        if (beat < -1 || beat > e.scene.end + 1) continue;

        // From one cell to the next but one, which is less than a beat, so a fade doesn't count.
        const auto loud = (std::size_t) (isEntry ? i + 1 : i - 2), silent = (std::size_t) (isEntry ? i - 2 : i + 1), edge = (std::size_t) i;
        if (voice.gain[loud] < 0.25 || voice.gain[silent] > 0.15 * voice.gain[loud]) continue;
        if (voice.sung[edge] <= 0 || voice.sung[edge - 1] <= 0 || voice.heard (loud) <= 0) continue;

        // An echo is made of the last words, so they may be cut for it.
        if (! isEntry && std::max (e.scene.effect (side, engine::Fx::echo, beat - 0.25), e.scene.effect (side, engine::Fx::reverb, beat - 0.25)) > 0.15f) continue;

        const double seconds = missing (voice, isEntry ? edge - 1 : edge, isEntry ? -1 : 1) * secondsPerBeat (e, beat);
        bool answered = false;
        for (std::size_t k = 0; k < 4; ++k) answered = answered || other.heard (edge + (isEntry ? 0 : k)) > 0;
        if (! worst || seconds > worst->seconds) worst = Cut { beat, seconds, isEntry, answered };
    }

    return worst;
}
}

Judgment vocalClash (const Evidence& e)
{
    const auto &a = e.voices.out, &b = e.voices.in;
    double seconds = 0, first = 0, last = 0;

    for (std::size_t i = 0; i < a.sung.size(); ++i)
    {
        const double x = a.heard (i), y = b.heard (i), beat = beatOf (e, i);
        if (x <= 0 || y <= 0 || std::max (x, y) > covered * std::min (x, y)) continue;
        if (10 * std::log10 (std::max (x, y)) < -45) continue;
        if (seconds == 0) first = beat;
        last = beat + step;
        seconds += step * secondsPerBeat (e, beat);
    }

    // Without stems only lines are known, and a line has gaps in it.
    const bool isCertain = a.isCertain && b.isCertain;
    auto j = judged ("vocal clash", Aspect::voice, seconds, isCertain ? Limits { 0.5, 1 } : Limits { 1, 3 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = seconds > 0 ? "both sing for " + dsp::printNumber (seconds, 1) + " s" : "never two voices at once";
        return j;
    }

    j.finding.startBar = first / 4;
    j.finding.endBar = last / 4;
    j.finding.text = "both sing for " + dsp::printNumber (seconds, 1) + " s, " + barsFrom (first, last);

    const double change = e.scene.change;
    const auto quiet = [] (const Voices::Side& s) { return std::string (s.isCertain ? " off" : " to -15"); };
    std::vector<std::string> steps;
    if (first < change - 0.5) steps.push_back ("turn " + laneFor (b, "in") + quiet (b) + " until " + barAt (std::min (std::ceil (last), change)));
    if (last > change + 0.5)  steps.push_back ("turn " + laneFor (a, "out") + quiet (a) + " at " + barAt (std::max (std::floor (first), change)));
    for (auto& s : steps) j.finding.advice += (j.finding.advice.empty() ? "" : ", and ") + s;
    return j;
}

Judgment voiceCut (const Evidence& e)
{
    if (e.scene.out.analysis().vocals.empty() && e.scene.in.analysis().vocals.empty()) return {};
    // A layer comes and goes, and the track under it stays.
    const bool isLayer = e.scene.isLayer();
    const auto leaving = isLayer ? worstCut (e, e.scene.in, e.voices.in, e.voices.out, false) : worstCut (e, e.scene.out, e.voices.out, e.voices.in, false);
    const auto coming = worstCut (e, e.scene.in, e.voices.in, e.voices.out, true);

    // Losing the end of a line is worse than missing its beginning.
    // Nobody sings for longer than a breath lasts, so such a voice is a sound that may start anywhere.
    constexpr double breath = 6, bearable = 0.95;
    const auto weight = [&] (const std::optional<Cut>& c)
    {
        if (! c) return 0.0;
        if (c->isEntry) return c->seconds > breath ? 0.0 : std::min (c->seconds * 0.5, bearable);
        return c->seconds * (c->isAnswered ? 0.5 : 1.0);
    };
    const auto& cut = weight (leaving) >= weight (coming) ? leaving : coming;
    const auto& voice = cut && (cut->isEntry || isLayer) ? e.voices.in : e.voices.out;

    // Without stems only the line is known and not whether somebody sings right there, which is no more than a warning.
    const double value = voice.isCertain ? weight (cut) : std::min (weight (cut), bearable);
    auto j = judged ("voice cut", Aspect::voice, value, { 0.4, 1 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = "no line is cut";
        return j;
    }

    j.finding.value = cut->seconds;
    j.finding.startBar = cut->beat / 4;
    j.finding.endBar = cut->beat / 4 + 0.25;
    const auto length = dsp::printNumber (cut->seconds, 1) + " s";

    if (cut->isEntry)
    {
        j.finding.text = "the new voice comes in " + length + " into a line, at bar " + barAt (cut->beat);
        const auto next = nextLine (e, voice, cut->beat);
        j.finding.advice = next ? "keep " + laneFor (voice, "in") + (voice.isCertain ? " off" : " low") + " until the next line starts at " + barAt (*next)
                                : "enter where a line starts, or keep " + laneFor (voice, "in") + (voice.isCertain ? " off" : " low") + " for longer";
        return j;
    }

    j.finding.text = (isLayer ? "its voice is cut off " : "the old voice is cut off ") + length + " before its line ends, at bar " + barAt (cut->beat);
    const double lineEnd = std::ceil (cut->beat + cut->seconds / secondsPerBeat (e, cut->beat));
    j.finding.advice = lineEnd <= e.scene.end ? "leave " + laneFor (voice, "out") + " on until " + barAt (lineEnd) + ", or turn out.echo up half a bar before"
                                              : "turn out.echo up half a bar before, or begin the mix where a line ends";
    return j;
}
}
