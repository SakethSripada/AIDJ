#include "critic/measure/Heard.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
constexpr int hop = SpectrumMeter::size / 2;

/** Averages moments into beats. Each moment belongs to the beat that its middle is in. */
class BeatMeans
{
public:
    explicit BeatMeans (int beats) : sums ((std::size_t) beats), counts ((std::size_t) beats) {}

    void add (double beat, const Spectrum& s)
    {
        const auto i = (std::ptrdiff_t) std::floor (beat);
        if (i < 0 || i >= (std::ptrdiff_t) sums.size()) return;
        sums[(std::size_t) i] += s;
        ++counts[(std::size_t) i];
    }

    std::vector<Spectrum> take()
    {
        for (std::size_t i = 0; i < sums.size(); ++i)
            if (counts[i] > 0) sums[i] = sums[i] * (1.0 / counts[i]);
        return std::move (sums);
    }

private:
    std::vector<Spectrum> sums;
    std::vector<int> counts;
};

/** Reads a window of a recording, all stems together. */
class SourceReader
{
public:
    explicit SourceReader (AssetRef a) : asset (std::move (a)) {}

    SpectrumMeter::Channels read (Frame start)
    {
        for (auto& c : sum) c.fill (0);
        for (int stem = 0; asset != nullptr && stem < asset->stems(); ++stem)
        {
            asset->read (stem, start, part[0], part[1]);
            for (std::size_t c = 0; c < 2; ++c)
                for (std::size_t i = 0; i < sum[c].size(); ++i) sum[c][i] += part[c][i];
        }
        return { std::span<const float> (sum[0]), std::span<const float> (sum[1]) };
    }

private:
    AssetRef asset;
    std::array<std::array<float, SpectrumMeter::size>, 2> sum {}, part {};
};

const Section* strongestSection (const TrackAnalysis& a)
{
    const Section* best = nullptr;
    for (const auto& s : a.sections)
        if (s.bars > 0 && (best == nullptr || s.energy > best->energy)) best = &s;
    return best;
}

/** How loud the first bars of the strongest section are, which is what tracks are matched by. */
double loudestOf (const Side& side, double sampleRate, SpectrumMeter& meter, SourceReader& reader, const std::vector<Spectrum>& own)
{
    const auto* section = strongestSection (side.analysis());
    double sum = 0;
    int count = 0;

    if (section != nullptr)
    {
        const auto& grid = side.analysis().grid;
        const double from = grid.secondsAt (section->bar * 4.0) * sampleRate, to = grid.secondsAt ((section->bar + std::min (section->bars, 8)) * 4.0) * sampleRate;
        for (double at = from; at + SpectrumMeter::size <= to; at += SpectrumMeter::size, ++count) sum += meter.measure (reader.read ((Frame) at)).loudness;
        if (sum > 0) return toLufs (sum / count * side.matching * side.matching);
    }

    for (const auto& s : own) sum = std::max (sum, s.loudness);
    return sum > 0 ? toLufs (sum) : -14;
}
}

Heard::Heard (const Scene& s) : scene (s)
{
    SpectrumMeter meter (scene.rate());
    const auto frames = (Frame) scene.sound.master[0].size();

    const auto measure = [&] (const engine::RenderResult::Stereo& sound, const Side* side)
    {
        BeatMeans means (scene.beats);
        for (Frame at = 0; at + SpectrumMeter::size <= frames; at += hop)
        {
            const double beat = scene.beatAt ((double) (at + hop));
            if (side != nullptr && ! side->isThereAt (scene.start + beat) && scene.start + beat < side->place->startBeat) continue;
            means.add (beat - scene.firstBeat, meter.measure ({ std::span (sound[0]).subspan ((std::size_t) at, SpectrumMeter::size), std::span (sound[1]).subspan ((std::size_t) at, SpectrumMeter::size) }));
        }
        return means.take();
    };

    const auto measureSide = [&] (const Side& side)
    {
        SideLevels levels;
        SourceReader reader (side.asset);
        BeatMeans means (scene.beats);

        for (Frame at = 0; at < frames; at += hop)
        {
            const double beat = scene.beatAt ((double) at);
            if (! side.isThereAt (scene.start + beat)) continue;
            const auto source = (Frame) side.sourceFrameAt (scene.start + beat, scene.rate());
            means.add (beat - scene.firstBeat, meter.measure (reader.read (source - hop)) * (side.matching * side.matching));
        }

        levels.own = means.take();
        levels.heard = side.sound != nullptr ? measure (*side.sound, &side) : std::vector<Spectrum> ((std::size_t) scene.beats);
        levels.loudest = loudestOf (side, scene.rate(), meter, reader, levels.own);
        return levels;
    };

    master = measure (scene.sound.master, nullptr);
    out = measureSide (scene.out);
    in = measureSide (scene.in);

    std::vector<double> lows;
    for (std::size_t i = 0; i < master.size(); ++i) lows.push_back (std::max (out.own[i].low, in.own[i].low));
    if (! lows.empty())
    {
        const auto high = lows.begin() + (std::ptrdiff_t) (lows.size() * 8 / 10);
        std::nth_element (lows.begin(), high, lows.end());
        usualLow = *high;
    }
}

int Heard::indexOf (double beat) const
{
    return std::clamp ((int) std::floor (beat - scene.firstBeat + 1.0e-6), 0, beats());
}

Spectrum Heard::mean (const std::vector<Spectrum>& list, int from, int to)
{
    Spectrum sum;
    from = std::max (from, 0);
    to = std::min (to, (int) list.size());
    for (int i = from; i < to; ++i) sum += list[(std::size_t) i];
    return to > from ? sum * (1.0 / (to - from)) : sum;
}
}
