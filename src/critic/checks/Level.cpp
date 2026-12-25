#include "critic/checks/Checks.h"
#include "dsp/core/Math.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
std::string decibels (double x)                 { return dsp::printNumber (std::abs (x), 1) + " dB"; }

/** How loud a track is meant to be there, in LU from its strongest section. */
double meant (const SideLevels& s, int from, int to)
{
    const auto own = Heard::mean (s.own, from, to).loudness;
    return own > 0 ? toLufs (own) - s.loudest : -100;
}

/** Whether it is heard about as loud as it would be alone. */
bool leads (const SideLevels& s, int from, int to)
{
    const auto own = Heard::mean (s.own, from, to).loudness;
    return own > 0 && Heard::mean (s.heard, from, to).loudness > 0.25 * own;
}

/** The highest sample in each hundredth of a second, or its energy. */
constexpr int stepsPerSecond = 100;

template <class Measure>
std::vector<double> envelope (const engine::RenderResult::Stereo& sound, double rate, const Measure& measure)
{
    const auto length = (std::size_t) (rate / stepsPerSecond);
    std::vector<double> result;
    for (std::size_t at = 0; at + length <= sound[0].size(); at += length)
        result.push_back (std::max (measure (std::span (sound[0]).subspan (at, length)), measure (std::span (sound[1]).subspan (at, length))));
    return result;
}

double energyOf (std::span<const float> x)
{
    double sum = 0;
    for (const float v : x) sum += (double) v * v;
    return sum / (double) x.size();
}
}

Judgment loudnessStep (const Evidence& e)
{
    const auto& h = e.heard;
    const int change = h.indexOf (e.scene.change), end = h.indexOf (std::ceil (e.scene.end));

    // Each track is judged where it leads: the old one before the change, or before the mix if its end dissolves
    // on purpose, and the new one from where the old one has left.
    const int until = holdsBack (e.scene) ? h.indexOf (0) : change, before = std::max (0, until - 16);
    int from = change;
    while (from < end && h.out.heard[(std::size_t) from].loudness > 0.25 * h.in.heard[(std::size_t) from].loudness) ++from;
    const int after = std::min (h.beats(), from + 16);
    if (until - before < 4 || after - from < 4) return {};

    // Tracks get louder and quieter by themselves: a drop after a build is no fault. What counts is the rest.
    double planned = meant (h.in, from, after), start = meant (h.out, before, until);
    if (leads (h.out, from, after)) planned = std::max (planned, meant (h.out, from, after));
    if (leads (h.in, before, until)) start = std::max (start, meant (h.in, before, until));
    if (planned < -40 || start < -40) return {};

    const double step = toLufs (Heard::mean (h.master, from, after).loudness) - toLufs (Heard::mean (h.master, before, until).loudness);
    const double extra = step - (planned - start);
    auto j = judged ("loudness step", Aspect::level, std::abs (extra), { 3, 4 });
    j.finding.value = extra;
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = decibels (extra);
        return j;
    }

    j.finding.startBar = e.scene.change / 4;
    j.finding.endBar = e.scene.change / 4 + 4;
    j.finding.text = "it gets " + decibels (extra) + (extra > 0 ? " louder" : " quieter") + " at bar " + barAt (e.scene.change) + " than the music calls for";
    const auto wanted = dsp::printNumber (e.scene.in.item->gainDb - extra, 1);
    j.finding.advice = "set gain=" + wanted + " on i" + std::to_string (e.scene.mix.to) + ", or check in.vol after " + barAt (e.scene.change);
    return j;
}

Judgment energyHole (const Evidence& e)
{
    const auto& h = e.heard;
    constexpr int window = 4;
    double deepest = 0, at = 0;

    for (int i = h.indexOf (0); i + window <= h.indexOf (std::ceil (e.scene.end)); ++i)
    {
        // As loud as the one that leads would be by itself.
        const auto& leader = h.beatOf (i) + window / 2 < e.scene.change ? h.out : h.in;
        const double offered = Heard::mean (leader.own, i, i + window).loudness;
        const double heard = Heard::mean (h.master, i, i + window).loudness;
        if (offered <= 0 || toLufs (offered) < std::max (h.out.loudest, h.in.loudest) - 14) continue;
        if (const double depth = toLufs (offered) - toLufs (heard); depth > deepest) { deepest = depth; at = h.beatOf (i); }
    }

    auto j = judged ("energy hole", Aspect::level, deepest, holdsBack (e.scene) ? Limits { 12, 24 } : Limits { 5, 8 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = "at most " + decibels (deepest) + " down";
        return j;
    }

    j.finding.startBar = at / 4;
    j.finding.endBar = (at + window) / 4;
    j.finding.text = "the mix sags by " + decibels (deepest) + " around bar " + barAt (at);
    j.finding.advice = at < e.scene.change ? "keep out.vol, out.mid and out.low up until " + barAt (e.scene.change) : "bring in.vol, in.mid and in.low up at " + barAt (std::max (e.scene.change, std::floor (at)));
    return j;
}

Judgment silence (const Evidence& e)
{
    const auto levels = envelope (e.scene.sound.master, e.scene.rate(), energyOf);
    if (levels.empty()) return {};
    auto sorted = levels;
    const auto middle = sorted.begin() + (std::ptrdiff_t) (sorted.size() / 2);
    std::nth_element (sorted.begin(), middle, sorted.end());
    const double threshold = std::max (*middle * 0.001, 1.0e-9);

    std::size_t longest = 0, end = 0, run = 0;
    for (std::size_t i = 0; i < levels.size(); ++i)
    {
        run = levels[i] < threshold ? run + 1 : 0;
        if (run > longest) { longest = run; end = i + 1; }
    }

    const double seconds = (double) longest / stepsPerSecond;
    auto j = judged ("silence", Aspect::level, seconds, { 0.55, 1 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = seconds < 0.1 ? "none" : dsp::printNumber (seconds, 1) + " s";
        return j;
    }

    const double last = e.scene.beatAt ((double) end * e.scene.rate() / stepsPerSecond), first = e.scene.beatAt ((double) (end - longest) * e.scene.rate() / stepsPerSecond);
    j.finding.startBar = first / 4;
    j.finding.endBar = last / 4;
    j.finding.text = "nothing is heard for " + dsp::printNumber (seconds, 1) + " s, " + barsFrom (first, last);
    j.finding.advice = first < e.scene.change ? "let the old track play until " + barAt (last) + ", or start the new one at " + barAt (first) + " where it already has sound"
                                              : "enter the new track where it has sound, or keep the old one until " + barAt (last);
    return j;
}

Judgment clipping (const Evidence& e)
{
    const auto& s = e.scene.sound;
    const auto isBroken = [] (std::span<const float> x) { return std::any_of (x.begin(), x.end(), [] (float v) { return ! (std::abs (v) < 1.0f); }) ? 1.0 : 0.0; };
    const auto broken = envelope (s.master, s.sampleRate, isBroken);
    const bool clips = std::any_of (broken.begin(), broken.end(), [] (double x) { return x > 0; });

    // The limiter keeps the master below -1 dB. How hard it has to work shows in what goes into it.
    engine::RenderResult::Stereo sum;
    for (std::size_t c = 0; c < 2; ++c)
    {
        sum[c].assign (s.master[c].size(), 0);
        for (const auto& deck : s.decks)
            for (std::size_t i = 0; i < deck[c].size(); ++i) sum[c][i] += deck[c][i];
    }
    const auto peaks = envelope (sum, s.sampleRate, [] (std::span<const float> x) { float peak = 0; for (const float v : x) peak = std::max (peak, std::abs (v)); return (double) peak; });

    // The highest peak of each beat; what one beat in ten goes beyond.
    std::vector<double> beats;
    for (int beat = 0; beat < e.scene.beats; ++beat)
    {
        const auto index = [&] (int b) { return (std::size_t) std::clamp (e.scene.frameAt (e.scene.firstBeat + b) / s.sampleRate * stepsPerSecond, 0.0, (double) peaks.size()); };
        double peak = 0;
        for (auto i = index (beat); i < index (beat + 1); ++i) peak = std::max (peak, peaks[i]);
        beats.push_back (peak);
    }
    if (beats.empty()) return {};

    auto sorted = beats;
    const auto high = sorted.begin() + (std::ptrdiff_t) (sorted.size() * 9 / 10);
    std::nth_element (sorted.begin(), high, sorted.end());
    const double reduction = std::max (0.0, 20 * std::log10 (std::max (*high, 1.0e-6)) + 1);

    auto j = judged ("clipping", Aspect::level, clips ? 100 : reduction, { 3, 5 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = reduction > 0.5 ? "the limiter takes off " + decibels (reduction) : "headroom left";
        return j;
    }

    const auto isLoud = [&] (double p) { return p >= *high; };
    const auto first = std::find_if (beats.begin(), beats.end(), isLoud) - beats.begin(), last = beats.rend() - std::find_if (beats.rbegin(), beats.rend(), isLoud);
    j.finding.value = reduction;
    j.finding.startBar = (double) (e.scene.firstBeat + first) / 4;
    j.finding.endBar = (double) (e.scene.firstBeat + last) / 4;
    j.finding.text = clips ? "the master clips" : "the limiter has to take off " + decibels (reduction) + ", which flattens the kick";

    const bool isNew = Heard::mean (e.heard.in.heard, (int) first, (int) last).loudness > Heard::mean (e.heard.out.heard, (int) first, (int) last).loudness;
    const auto* item = isNew ? e.scene.in.item : e.scene.out.item;
    j.finding.advice = "set gain=" + dsp::printNumber (item->gainDb - reduction, 1) + " on i" + std::to_string (item->id) + ", and look for bands above 0 dB";
    return j;
}

Judgment cutTail (const Evidence& e)
{
    if (e.scene.out.sound == nullptr) return {};
    const auto &s = e.scene;
    const auto levels = envelope (*s.out.sound, s.rate(), energyOf), others = s.in.sound != nullptr ? envelope (*s.in.sound, s.rate(), energyOf) : std::vector<double> (levels.size());

    const auto mean = [&] (const std::vector<double>& x, double fromBeat, double toBeat)
    {
        const auto index = [&] (double b) { return (std::size_t) std::clamp (s.frameAt (b) / s.rate() * stepsPerSecond, 0.0, (double) x.size()); };
        const auto from = index (fromBeat), to = index (toBeat);
        double sum = 0;
        for (auto i = from; i < to; ++i) sum += x[i];
        return to > from ? sum / (double) (to - from) : 0;
    };

    double worst = 0, at = 0;
    bool isAlone = false;
    for (double beat = 1; beat <= std::ceil (s.end); ++beat)
    {
        // Where the new track comes in at the same moment or a beat before, the old one may stop.
        const double before = mean (levels, beat - 1, beat), after = mean (levels, beat + 0.1, beat + 1);
        if (before <= 0 || toLufs (before) < -40 || after > 0.01 * before || before < 0.05 * mean (levels, beat - 2, beat - 1)) continue;
        if (mean (others, beat, beat + 1) > 2.5 * std::min (mean (others, beat - 1, beat), mean (others, beat - 2, beat - 1))) continue;

        // Some music stops by itself.
        const int i = e.heard.indexOf (beat);
        if (beat < s.out.place->endBeat - s.start - 0.1 && i > 0 && i < e.heard.beats() && e.heard.out.own[(std::size_t) i].loudness < 0.05 * e.heard.out.own[(std::size_t) i - 1].loudness) continue;

        // The kick would hide in numbers what it doesn't hide in a room, so it is weighed as ears do. On the first
        // beat of a phrase much is expected to stop.
        const auto k = (std::size_t) std::max (0, i - 1);
        const double other = e.heard.in.heard[k].loudness, onPhrase = std::abs (std::remainder (beat - s.change, 16)) < 0.1 ? 6 : 0;
        const double prominence = other > 0 ? std::clamp (12 + toDb (e.heard.out.heard[k].loudness / other) - onPhrase, 0.0, 24.0) : 24;
        if (prominence > worst) { worst = prominence; at = beat; isAlone = prominence + onPhrase > 18; }
    }

    // 12 dB below the other track nobody misses it. As loud as that one it leaves a hole.
    auto j = judged ("cut tail", Aspect::level, worst, { 3, 7 });
    if (j.finding.level == Finding::Level::fine)
    {
        j.finding.text = "the old track leaves smoothly";
        return j;
    }

    j.finding.startBar = at / 4;
    j.finding.endBar = at / 4 + 0.25;
    j.finding.text = "the old track stops dead at bar " + barAt (at) + " while it is still loud" + (isAlone ? ", and nothing takes its place" : "");
    j.finding.advice = "fade out.vol to off from " + barAt (std::max (s.change, at - 16)) + " to " + barAt (at) + ", or turn out.echo up half a bar before";
    return j;
}
}
