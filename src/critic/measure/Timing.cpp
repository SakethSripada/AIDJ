#include "critic/measure/Timing.h"
#include "dsp/core/Math.h"
#include <algorithm>

namespace spritz::critic
{
namespace
{
constexpr int size = 512, hop = 128;            // 3 ms from one to the next at 44.1 kHz
constexpr int cellsPerBeat = 192, cells = cellsPerBeat * 4;
constexpr std::size_t numRanges = 3;            // lows, mids, highs

/** When something begins, in three ranges, as a curve over the rendered sound. */
struct Onsets
{
    std::array<std::vector<float>, numRanges> curves;

    Onsets (const engine::RenderResult::Stereo& sound, double sampleRate, Frame from, Frame to)
    {
        dsp::Fft fft (size);
        dsp::AlignedVector window ((std::size_t) size), x ((std::size_t) size), spectrum ((std::size_t) size);
        for (int i = 0; i < size; ++i) window[(std::size_t) i] = (float) (0.5 - 0.5 * std::cos (dsp::twoPi * (i + 0.5) / size));

        const auto edge = [&] (double hz) { return (std::size_t) std::lround (hz * size / sampleRate); };
        const std::array<std::size_t, numRanges + 1> edges { 1, edge (200), edge (2500), edge (16000) };
        std::vector<float> before ((std::size_t) size / 2);

        const auto count = (std::size_t) std::max<Frame> (0, (to - from) / hop);
        for (auto& c : curves) c.resize (count);

        for (std::size_t n = 0; n < count; ++n)
        {
            const Frame start = from + (Frame) n * hop - size / 2;
            for (std::size_t i = 0; i < (std::size_t) size; ++i)
            {
                const auto at = start + (Frame) i;
                x[i] = at >= 0 && at < (Frame) sound[0].size() ? (sound[0][(std::size_t) at] + sound[1][(std::size_t) at]) * window[i] : 0.0f;
            }
            fft.forward (x.data(), spectrum.data());

            for (std::size_t r = 0; r < numRanges; ++r)
                for (std::size_t bin = edges[r]; bin < edges[r + 1]; ++bin)
                {
                    // The fourth root of the power brings quiet hats and loud kicks closer together.
                    const float level = std::sqrt (std::sqrt (spectrum[2 * bin] * spectrum[2 * bin] + spectrum[2 * bin + 1] * spectrum[2 * bin + 1]));
                    if (n > 0) curves[r][n] += std::max (0.0f, level - before[bin]);
                    before[bin] = level;
                }
        }
    }
};

/** One bar of rhythm: the onsets of many bars on top of each other. */
struct Pattern
{
    std::array<std::array<double, cells>, numRanges> ranges {};
    std::array<double, numRanges> strength {};

    void finish()
    {
        for (std::size_t r = 0; r < numRanges; ++r)
        {
            // Smoothed over 5 ms or so, so that neighboring cells speak for the same moment.
            auto& p = ranges[r];
            auto smooth = p;
            for (int i = 0; i < cells; ++i)
                smooth[(std::size_t) i] = 0.25 * p[(std::size_t) ((i + cells - 1) % cells)] + 0.5 * p[(std::size_t) i] + 0.25 * p[(std::size_t) ((i + 1) % cells)];

            double mean = 0, power = 0;
            for (const double x : smooth) mean += x / cells;
            for (const double x : smooth) power += (x - mean) * (x - mean) / cells;
            strength[r] = mean > 0 ? std::sqrt (power) / mean : 0;
            const double scale = power > 0 ? 1 / std::sqrt (power * cells) : 0;
            for (std::size_t i = 0; i < cells; ++i) p[i] = (smooth[i] - mean) * scale;
        }
    }
};

/** How alike two patterns are if the second is moved earlier by some cells. */
double likeness (const Pattern& a, const Pattern& b, int shift)
{
    double sum = 0, weights = 0;
    for (std::size_t r = 0; r < numRanges; ++r)
    {
        const double weight = std::min (a.strength[r], b.strength[r]);
        double together = 0;
        for (int i = 0; i < cells; ++i) together += a.ranges[r][(std::size_t) i] * b.ranges[r][(std::size_t) ((i + shift + 2 * cells) % cells)];
        sum += weight * together;
        weights += weight;
    }
    return weights > 0 ? sum / weights : 0;
}

class Listener
{
public:
    Listener (const Heard& h, const Side& s, const SideLevels& l, int fromBeat, int toBeat)
        : scene (h.scene), side (s), levels (l), first (std::max (fromBeat, scene.firstBeat)), last (std::min (toBeat, scene.lastBeat())),
          origin ((Frame) scene.frameAt (first)), onsets (*s.sound, scene.rate(), origin, (Frame) scene.frameAt (last))
    {
    }

    /** A track that is hardly there, or only as an echo, has no say in where the beat is. */
    bool countsAt (int beat) const
    {
        const auto i = (std::size_t) (beat - scene.firstBeat);
        return beat >= first && beat < last && side.isThereAt (scene.start + beat) && scene.value (side, engine::DeckParam::fader, beat + 0.5) > 0.05f
               && toLufs (levels.heard[i].loudness) > levels.loudest - 30;
    }

    std::optional<Pattern> pattern (int from, int to) const
    {
        Pattern p;
        int counted = 0;
        for (int beat = std::max (from, first); beat < std::min (to, last); ++beat)
        {
            if (! countsAt (beat)) continue;
            ++counted;
            const double start = scene.frameAt (beat), length = scene.frameAt (beat + 1) - start;
            const int place = ((beat % 4) + 4) % 4 * cellsPerBeat;

            for (int cell = 0; cell < cellsPerBeat; ++cell)
            {
                const double at = std::max (0.0, (start + length * cell / cellsPerBeat - (double) origin) / hop);
                const auto n = (std::size_t) at;
                for (std::size_t r = 0; r < numRanges; ++r)
                    if (const auto& c = onsets.curves[r]; n + 1 < c.size())
                        p.ranges[r][(std::size_t) (place + cell)] += c[n] + (c[n + 1] - c[n]) * (at - (double) n);
            }
        }

        if (counted < 8) return {};
        p.finish();
        return p;
    }

private:
    const Scene& scene;
    const Side& side;
    const SideLevels& levels;
    int first, last;
    Frame origin;
    Onsets onsets;
};

struct Best { double cells = 0, likeness = 0; };

/** The best shift within half a beat. One that is near 0 wins unless another is clearly better, because hats
    between the beats look a lot like hats on them. */
Best bestShift (const Pattern& a, const Pattern& b, double cellMilliseconds)
{
    const int most = cellsPerBeat / 2, near = std::min (most, (int) std::lround (60 / cellMilliseconds));
    std::vector<double> all;
    for (int shift = -most; shift <= most; ++shift) all.push_back (likeness (a, b, shift));

    const auto peakIn = [&] (int from, int to) { return (int) (std::max_element (all.begin() + from, all.begin() + to + 1) - all.begin()); };
    int peak = peakIn (most - near, most + near);
    if (const int any = peakIn (0, 2 * most); all[(std::size_t) any] > all[(std::size_t) peak] * 1.5 + 0.1) peak = any;

    const double y = all[(std::size_t) peak];
    double fraction = 0;
    if (peak > 0 && peak < 2 * most)
        if (const double l = all[(std::size_t) peak - 1], r = all[(std::size_t) peak + 1]; l + r < 2 * y) fraction = 0.5 * (l - r) / (l + r - 2 * y);
    return { peak - most + fraction, y };
}
}

Timing measureTiming (const Heard& heard)
{
    const auto& scene = heard.scene;
    Timing result;
    if (scene.out.sound == nullptr || scene.in.sound == nullptr) return result;

    // Eight bars on either side, as each track has its beat to itself there.
    const int end = (int) std::ceil (scene.end);
    const Listener out (heard, scene.out, heard.out, -32, end), in (heard, scene.in, heard.in, 0, end + 32);
    const double cellMilliseconds = 60000 / scene.tempo().bpmAt (scene.tempo().frameAt (scene.start + scene.change)) / cellsPerBeat;

    const auto a = out.pattern (-32, end), b = in.pattern (0, end + 32);
    if (! a || ! b) return result;

    const auto all = bestShift (*a, *b, cellMilliseconds);
    result.offset = BeatOffset { all.cells * cellMilliseconds, all.likeness, 0, scene.end };

    // Two beats that drift apart are together somewhere, so each half of the mix is looked at by itself too.
    for (const auto& [from, to] : { std::pair (0, end / 2), std::pair (end / 2, end) })
    {
        const auto x = out.pattern (from, to), y = in.pattern (from, to);
        if (! x || ! y) continue;
        const auto part = bestShift (*x, *y, cellMilliseconds);
        // Drift is small. Half a beat in one half only comes from parts that differ, as the kick of one and the bass of the other.
        constexpr double most = 90;
        const double size = std::abs (part.cells * cellMilliseconds);
        if (part.likeness > 0.3 && size < most && size > std::abs (result.offset->milliseconds))
            result.offset = BeatOffset { part.cells * cellMilliseconds, part.likeness, (double) from, (double) to };
    }

    const int base = (int) std::lround (all.cells);
    const double now = likeness (*a, *b, base);
    for (const int beats : { 1, 2, 3 })
        if (const double gain = likeness (*a, *b, base + beats * cellsPerBeat) - now; gain > result.backbeatGain)
        {
            result.backbeatGain = gain;
            result.backbeatShift = beats;
        }

    return result;
}
}
