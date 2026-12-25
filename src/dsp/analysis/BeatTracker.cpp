#include "BeatTracker.h"
#include "dsp/filter/Svf.h"
#include "dsp/spectral/Fft.h"
#include <array>
#include <numeric>
#include <optional>

namespace spritz::dsp
{
namespace
{
constexpr double rate = RhythmAnalysis::curveRate;
constexpr double slowest = 55, fastest = 215;

/** The onset curve with its slow changes in level taken out, so that quiet parts count as well. */
std::vector<float> leveled (const std::vector<float>& curve)
{
    const auto count = (std::ptrdiff_t) curve.size(), reach = (std::ptrdiff_t) (2.0 * rate);
    std::vector<double> sums (curve.size() + 1), squares (curve.size() + 1);

    for (std::size_t i = 0; i < curve.size(); ++i)
    {
        sums[i + 1] = sums[i] + curve[i];
        squares[i + 1] = squares[i] + (double) curve[i] * curve[i];
    }

    const double overall = std::sqrt (squares.back() / (double) std::max<std::ptrdiff_t> (1, count));
    std::vector<float> result (curve.size());

    for (std::ptrdiff_t i = 0; i < count; ++i)
    {
        const auto from = (std::size_t) std::max<std::ptrdiff_t> (0, i - reach), to = (std::size_t) std::min (count, i + reach);
        const double n = (double) (to - from), mean = (sums[to] - sums[from]) / n;
        const double spread = std::sqrt (std::max (0.0, (squares[to] - squares[from]) / n - mean * mean));
        result[(std::size_t) i] = (float) std::max (0.0, (curve[(std::size_t) i] - mean) / (spread + 0.2 * overall + 1.0e-9));
    }

    return result;
}

/** How alike the curve is to itself some time later, for every delay up to four of the slowest beats. */
std::vector<double> similarity (const std::vector<float>& curve)
{
    std::vector<double> result (std::min ((std::size_t) (60.0 / slowest * 4.0 * rate) + 3, curve.size() / 2 + 1));

    for (std::size_t lag = 0; lag < result.size(); ++lag)
    {
        for (std::size_t i = lag; i < curve.size(); ++i) result[lag] += (double) curve[i] * curve[i - lag];
        result[lag] /= (double) (curve.size() - lag);
    }

    return result;
}

/** The tempo as people would count it. */
double findTempo (const std::vector<float>& curve)
{
    const auto alike = similarity (curve);
    if (alike.empty() || alike[0] <= 0) return 0;

    const auto at = [&] (double lag)
    {
        // The peak near it, as playing isn't exact.
        const auto center = (std::size_t) std::lround (lag);
        double best = -1;
        for (auto i = center - std::min<std::size_t> (center, 2); i <= center + 2 && i < alike.size(); ++i) best = std::max (best, alike[i]);
        return best;
    };

    double best = 0, bestScore = 0;

    for (double bpm = slowest; bpm <= fastest; bpm *= 1.002)
    {
        const double lag = 60.0 / bpm * rate;
        double sum = 0, weights = 0;
        for (auto [multiple, weight] : { std::pair (1.0, 1.0), std::pair (2.0, 1.0), std::pair (4.0, 1.0), std::pair (0.5, 0.35) })
            if (const double value = at (lag * multiple); value >= 0) { sum += weight * value; weights += weight; }

        // People tap at about two beats a second, and rarely far from it.
        const double octaves = std::log2 (bpm / 118.0);
        const double score = weights > 0 ? sum / weights * std::exp (-0.5 * octaves * octaves / (0.75 * 0.75)) : 0.0;
        if (score > bestScore) { bestScore = score; best = bpm; }
    }

    return bestScore > alike[0] * 0.04 ? best : 0;
}

/** Frames of the beats: the strongest path whose steps stay near the period. */
std::vector<std::size_t> bestPath (const std::vector<float>& curve, double period)
{
    constexpr double evenness = 180;
    const auto count = curve.size();
    std::vector<double> score (count);
    std::vector<std::ptrdiff_t> before (count, -1);
    const auto nearest = (std::ptrdiff_t) std::lround (period * 0.6), farthest = (std::ptrdiff_t) std::lround (period * 1.6);

    std::vector<double> cost ((std::size_t) farthest + 1);
    for (auto step = nearest; step <= farthest; ++step) { const double away = std::log2 ((double) step / period); cost[(std::size_t) step] = evenness * away * away; }

    for (std::size_t i = 0; i < count; ++i)
    {
        // A hit counts for the frames next to it as well.
        const double here = 0.5 * curve[i] + 0.25 * ((i > 0 ? curve[i - 1] : 0.0f) + (i + 1 < count ? curve[i + 1] : 0.0f));
        double best = 0;

        for (auto step = nearest; step <= farthest && step <= (std::ptrdiff_t) i; ++step)
            if (const double value = score[i - (std::size_t) step] - cost[(std::size_t) step]; value > best) { best = value; before[i] = (std::ptrdiff_t) i - step; }

        score[i] = here + best;
    }

    if (count == 0) return {};
    const auto lastFrom = count - std::min (count, (std::size_t) std::lround (period * 1.1));
    auto i = std::max_element (score.begin() + (long) lastFrom, score.end()) - score.begin();
    std::vector<std::size_t> path;
    for (; i >= 0; i = before[(std::size_t) i]) path.push_back ((std::size_t) i);
    std::reverse (path.begin(), path.end());
    return path;
}

struct Line
{
    double start = 0, step = 0;                         // seconds
    double at (double n) const          { return start + step * n; }
};

struct Hit { double number, seconds, weight; };

/** Least squares, with hits that lie far off counting for less and less. */
Line fit (const std::vector<Hit>& hits, Line line)
{
    for (int pass = 0; pass < 12; ++pass)
    {
        const double width = pass < 4 ? 0.02 : 0.006;
        double w = 0, x = 0, y = 0;
        std::vector<double> weights;
        for (auto& h : hits)
        {
            const double away = (h.seconds - line.at (h.number)) / width;
            weights.push_back (h.weight / (1.0 + away * away));
            w += weights.back(); x += weights.back() * h.number; y += weights.back() * h.seconds;
        }

        x /= w; y /= w;
        double xx = 0, xy = 0;
        for (std::size_t i = 0; i < hits.size(); ++i) { xx += weights[i] * (hits[i].number - x) * (hits[i].number - x); xy += weights[i] * (hits[i].number - x) * (hits[i].seconds - y); }
        if (xx <= 0) return line;
        line.step = xy / xx;
        line.start = y - line.step * x;
    }

    return line;
}

/** The exact hits nearest to rough beats. */
std::vector<Hit> hitsNear (const std::vector<double>& beats, const RhythmAnalysis& rhythm)
{
    std::vector<Hit> hits;
    auto onset = rhythm.onsets.begin();

    for (std::size_t i = 0; i < beats.size(); ++i)
    {
        const auto secondsOf = [&] (const Onset& o) { return (double) o.frame / rhythm.sampleRate; };
        while (onset != rhythm.onsets.end() && secondsOf (*onset) < beats[i] - 0.04) ++onset;
        const Onset* best = nullptr;
        for (auto o = onset; o != rhythm.onsets.end() && secondsOf (*o) <= beats[i] + 0.04; ++o) if (best == nullptr || o->strength > best->strength) best = &*o;
        if (best != nullptr) hits.push_back ({ (double) i, secondsOf (*best), std::min (20.0, (double) best->strength) });
    }

    return hits;
}

/** A grid, if nearly all hits keep to it from the beginning to the end. */
std::optional<Line> findGrid (const std::vector<Hit>& hits, std::size_t numBeats)
{
    if (hits.size() < 4) return {};
    const auto half = hits.size() / 2;
    auto line = fit (hits, { hits.front().seconds - hits.front().number * (hits.back().seconds - hits.front().seconds) / (hits.back().number - hits.front().number),
                             (hits.back().seconds - hits.front().seconds) / (hits.back().number - hits.front().number) });

    // One that only fits the beginning isn't a grid, so it is looked at in parts.
    const std::size_t parts = std::clamp<std::size_t> (half / 8, 1, 12);
    double near = 0, all = 0;

    for (std::size_t p = 0; p < parts; ++p)
    {
        double sum = 0, weights = 0;
        for (auto i = p * hits.size() / parts; i < (p + 1) * hits.size() / parts; ++i)
        {
            const double away = hits[i].seconds - line.at (hits[i].number);
            all += hits[i].weight;
            if (std::abs (away) > 0.02) continue;
            near += hits[i].weight; sum += away * hits[i].weight; weights += hits[i].weight;
        }

        if (weights <= 0 || std::abs (sum / weights) > 0.006) return {};
    }

    if (near < all * 0.7) return {};

    // Nearly everything made with a computer has a whole or a half number for a tempo.
    const double bpm = 60.0 / line.step, round = std::round (bpm * 2.0) / 2.0;
    const double middle = (double) numBeats / 2.0, step = 60.0 / round;
    if (std::abs (step - line.step) * middle < 0.004) line = { line.at (middle) - step * middle, step };
    return line;
}

/** How much louder a part of the sound gets at each time. The octave is a copy of the buffer that
    still holds the band. */
std::vector<double> risesAt (const std::vector<double>& beats, const SampleBuffer& buffer, int octave, const auto& band)
{
    const double sampleRate = buffer.sampleRate() / (1 << octave);
    const auto frames = buffer.numFrames (octave);
    const auto coefficients = band (sampleRate);
    std::vector<double> sums ((std::size_t) frames + 1);
    Svf filter;

    for (std::int64_t i = 0; i < frames; ++i)
    {
        const double x = filter.process (buffer.channel (0, octave)[i] + buffer.channel (1, octave)[i], coefficients);
        sums[(std::size_t) i + 1] = sums[(std::size_t) i] + x * x;
    }

    const auto level = [&] (double from, double to)
    {
        const auto a = std::clamp<std::int64_t> ((std::int64_t) (from * sampleRate), 0, frames), b = std::clamp<std::int64_t> ((std::int64_t) (to * sampleRate), 0, frames);
        return b > a ? std::sqrt ((sums[(std::size_t) b] - sums[(std::size_t) a]) / (double) (b - a)) : 0.0;
    };

    std::vector<double> result;
    for (double beat : beats) result.push_back (std::max (0.0, level (beat - 0.01, beat + 0.07) - level (beat - 0.07, beat - 0.01)));
    return result;
}

/** Kicks and basses. */
std::vector<double> lowRises (const SampleBuffer& buffer, const std::vector<double>& beats)
{
    return risesAt (beats, buffer, 4, [] (double sampleRate) { return Svf::Coefficients::lowPass (130.0, std::sqrt (0.5), sampleRate); });
}

/** Snares and claps, mostly. */
std::vector<double> middleRises (const SampleBuffer& buffer, const std::vector<double>& beats)
{
    return risesAt (beats, buffer, 2, [] (double sampleRate) { return Svf::Coefficients::bandPass (2200.0, 1.0, sampleRate); });
}

/** How much the notes change at each beat. Chords change with the bar. */
std::vector<double> chordChanges (const SampleBuffer& buffer, const std::vector<double>& beats)
{
    constexpr int octave = 3, length = 2048;
    const double sampleRate = buffer.sampleRate() / 8.0;
    Fft fft (length);
    AlignedVector windowed (length), bins (length);
    std::vector<std::array<double, 12>> notes;

    for (double beat : beats)
    {
        std::array<double, 12> sum {};
        const auto start = (std::int64_t) ((beat + 0.03) * sampleRate);

        for (int i = 0; i < length; ++i)
        {
            const auto n = start + i;
            const float x = n >= 0 && n < buffer.numFrames (octave) ? buffer.channel (0, octave)[n] + buffer.channel (1, octave)[n] : 0.0f;
            windowed[(std::size_t) i] = x * (float) (0.5 - 0.5 * std::cos (twoPi * (i + 0.5) / length));
        }

        fft.forward (windowed.data(), bins.data());

        for (int bin = (int) (60.0 * length / sampleRate) + 1; bin < (int) (1200.0 * length / sampleRate); ++bin)
        {
            const double hz = bin * sampleRate / length, size = std::hypot (bins[2 * (std::size_t) bin], bins[2 * (std::size_t) bin + 1]);
            sum[(std::size_t) (((int) std::lround (12.0 * std::log2 (hz / 440.0)) % 12 + 12) % 12)] += size;
        }

        double norm = 0;
        for (double x : sum) norm += x * x;
        for (auto& x : sum) x /= std::sqrt (norm) + 1.0e-9;
        notes.push_back (sum);
    }

    std::vector<double> result (beats.size());
    for (std::size_t i = 1; i < notes.size(); ++i) result[i] = 1.0 - std::inner_product (notes[i].begin(), notes[i].end(), notes[i - 1].begin(), 0.0);
    return result;
}

/** How much of the differences between values is explained by their place in a period. */
double explainedBy (std::size_t period, const std::vector<double>& values)
{
    const double mean = std::accumulate (values.begin(), values.end(), 0.0) / (double) values.size();
    double explained = 0, all = 1.0e-12;
    for (double v : values) all += (v - mean) * (v - mean);

    for (std::size_t phase = 0; phase < std::min (period, values.size()); ++phase)
    {
        double part = 0, count = 0;
        for (auto i = phase; i < values.size(); i += period) { part += values[i] - mean; ++count; }
        explained += part * part / count;
    }

    return explained / all;
}

std::vector<double> halfway (const std::vector<double>& beats)
{
    std::vector<double> result;
    for (std::size_t i = 0; i < beats.size(); ++i)
    {
        result.push_back (beats[i]);
        if (i + 1 < beats.size()) result.push_back ((beats[i] + beats[i + 1]) / 2);
    }

    return result;
}

/** How many of the given beats go into one that people would count: 0.5, 1 or 2. The same hits
    can be counted at half or twice the tempo, but chords mostly change with each bar of four and
    not with every second one, and the snare tells every other beat from the ones between. */
double levelOf (const SampleBuffer& buffer, const std::vector<double>& beats, double tempo)
{
    const auto fine = halfway (beats);
    const auto chords = chordChanges (buffer, fine), snares = middleRises (buffer, fine);
    const auto gain = [] (const std::vector<double>& values, std::size_t period) { return explainedBy (period, values) - explainedBy (period / 2, values); };
    double best = 1, bestScore = -100;

    for (double level : { 1.0, 0.5, 2.0 })
    {
        const double bpm = tempo / level;
        if (bpm < slowest || bpm > fastest) continue;

        // People tap at about two beats a second. The weights were found with songs that aren't in the test.
        const double octaves = std::log2 (bpm / 108.0);
        const auto beat = (std::size_t) std::lround (2.0 * level);
        const double score = -0.4 * octaves * octaves + 4.5 * gain (chords, beat * 4) - 20.0 * gain (chords, beat * 8) + (beat > 1 ? 2.7 * gain (snares, beat) : 0.0);
        if (score > bestScore) { bestScore = score; best = level; }
    }

    return best;
}

/** The given beats, or twice or half as many. */
std::vector<double> atLevel (const SampleBuffer& buffer, std::vector<double> beats, double level)
{
    if (level == 0.5) return halfway (beats);
    if (level == 1.0) return beats;

    // Of the two ways to leave out every other beat, the one that keeps the kicks.
    const auto low = lowRises (buffer, beats);
    double even = 0, odd = 0;
    for (std::size_t i = 0; i < beats.size(); ++i) (i % 2 == 0 ? even : odd) += low[i];
    std::vector<double> result;
    for (std::size_t i = odd > even ? 1 : 0; i < beats.size(); i += 2) result.push_back (beats[i]);
    return result;
}

int findDownbeat (const SampleBuffer& buffer, const std::vector<double>& beats, const RhythmAnalysis& rhythm)
{
    if (beats.size() < 4) return 0;
    const auto low = lowRises (buffer, beats), chords = chordChanges (buffer, beats);
    std::array<double, 4> lows {}, changes {}, hits {};
    std::array<int, 4> counts {};

    for (std::size_t i = 0; i < beats.size(); ++i)
    {
        lows[i % 4] += low[i];
        changes[i % 4] += chords[i];
        const auto frame = (std::size_t) std::max (0.0, beats[i] * rate);
        float strongest = 0;
        for (auto f = frame - std::min<std::size_t> (frame, 3); f <= frame + 3 && f < rhythm.curve.size(); ++f) strongest = std::max (strongest, rhythm.curve[f]);
        hits[i % 4] += strongest;
        ++counts[i % 4];
    }

    const auto share = [&] (std::array<double, 4>& values)
    {
        double sum = 1.0e-9;
        for (std::size_t i = 0; i < 4; ++i) sum += values[i] /= counts[i];
        for (auto& v : values) v /= sum;
    };

    share (lows); share (changes); share (hits);
    int best = 0;
    double bestScore = -10;

    for (int p = 0; p < 4; ++p)
    {
        // The snare is on two and four, where there is little low down.
        const auto of = [p] (const std::array<double, 4>& v, int beat) { return v[(std::size_t) ((p + beat) % 4)]; };
        const double score = of (lows, 0) + 1.5 * of (changes, 0) + 0.3 * (of (lows, 2) - of (lows, 1) - of (lows, 3)) + 0.5 * (of (hits, 1) + of (hits, 3) - of (hits, 0) - of (hits, 2)) * 0.5;
        if (score > bestScore) { bestScore = score; best = p; }
    }

    return best;
}

/** Smooths what the path jitters by, a few beats at a time, and puts it on the exact hits. */
std::vector<double> smoothed (const std::vector<double>& beats, const std::vector<Hit>& hits)
{
    std::vector<double> result (beats.size());

    for (std::size_t i = 0; i < beats.size(); ++i)
    {
        std::vector<Hit> near;
        for (auto h = std::lower_bound (hits.begin(), hits.end(), (double) i - 3.0, [] (auto& a, double n) { return a.number < n; }); h != hits.end() && h->number <= (double) i + 3.0; ++h) near.push_back (*h);
        const auto from = i - std::min<std::size_t> (i, 3), to = std::min (i + 3, beats.size() - 1);
        const double step = (beats[to] - beats[from]) / (double) (to - from);
        const Line rough { beats[i] - step * (double) i, step };
        result[i] = near.size() >= 4 ? std::clamp (fit (near, rough).at ((double) i), beats[i] - 0.04, beats[i] + 0.04) : beats[i];
    }

    return result;
}
}

BeatAnalysis trackBeats (const SampleBuffer& buffer, const RhythmAnalysis& rhythm)
{
    BeatAnalysis result;
    const auto curve = leveled (rhythm.curve);
    const double tempo = curve.empty() ? 0.0 : findTempo (curve);
    if (tempo <= 0) return result;

    for (auto frame : bestPath (curve, 60.0 / tempo * rate)) result.beats.push_back ((double) frame / rate);
    if (result.beats.size() < 4) return {};

    result.beats = atLevel (buffer, result.beats, levelOf (buffer, result.beats, tempo));
    if (result.beats.size() < 4) return {};

    const double seconds = (double) rhythm.numFrames / rhythm.sampleRate;
    const auto hits = hitsNear (result.beats, rhythm);

    if (const auto grid = findGrid (hits, result.beats.size()))
    {
        // To both ends of the file, as a grid goes on where nothing is heard.
        result.isSteady = true;
        result.beats.clear();
        for (double n = std::ceil ((-0.01 - grid->start) / grid->step); grid->at (n) < seconds - 0.02; ++n) result.beats.push_back (std::max (0.0, grid->at (n)));
    }
    else
    {
        result.beats = smoothed (result.beats, hits);
    }

    result.beatsPerMinute = 60.0 * (double) (result.beats.size() - 1) / (result.beats.back() - result.beats.front());
    result.firstDownbeat = findDownbeat (buffer, result.beats, rhythm);

    double on = 0, all = 1.0e-9;
    for (auto& o : rhythm.onsets)
    {
        const double at = (double) o.frame / rhythm.sampleRate;
        const auto after = std::upper_bound (result.beats.begin() + 1, result.beats.end() - 1, at);
        const double place = (at - *(after - 1)) / (*after - *(after - 1)) * 4.0, away = std::abs (place - std::round (place)) / 4.0 * (*after - *(after - 1));
        all += o.strength;
        if (away < 0.015) on += o.strength;
    }

    result.confidence = (float) std::clamp (on / all, 0.0, 1.0);
    return result;
}
}
