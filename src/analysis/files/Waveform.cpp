#include "WaveformLevels.h"
#include "dsp/core/Denormals.h"
#include "dsp/filter/Crossover.h"
#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
namespace
{
using Column = Waveform::Column;

/** Where the mixer's isolator splits (engine/mixer/Tone.h), so that turning down the lows takes away exactly
    what is drawn as lows. */
constexpr std::array bandSplits { 246.0f, 2484.0f };

/** The bands are drawn on top of each other, the highs in front. In most music these leave the kick standing out
    behind the mids, and the mids behind the highs, as DJs know it from other programs. */
constexpr std::array bandGains { 1.0f, 0.75f, 0.7f };

/** For how many columns a peak stays. Half a period of the lowest frequency in each band, as it would look
    like a comb otherwise when zoomed in. After that it falls to a lower one by this factor in each column, as
    a slope and not in steps. Beats still start where they do. */
constexpr std::array holds { 5, 1, 0 };
constexpr std::array falls { 0.95f, 0.8f, 0.0f };

using Peaks = std::array<std::vector<float>, 3>;

/** Eight at a time, which compilers turn into vector instructions. */
float peakOf (const float* from, const float* to)
{
    std::array<float, 8> peaks {};
    for (; to - from >= 8; from += 8)
        for (std::size_t i = 0; i < 8; ++i)
        {
            const float x = std::abs (from[i]);
            peaks[i] = peaks[i] < x ? x : peaks[i];
        }
    float peak = *std::max_element (peaks.begin(), peaks.end());
    for (; from < to; ++from) peak = std::max (peak, std::abs (*from));
    return peak;
}

/** Of the louder channel. */
Peaks measure (const Audio& audio)
{
    const dsp::ScopedNoDenormals noDenormals;       // stems are silent for long stretches
    constexpr int blockSize = 512;
    dsp::Crossover crossover;
    crossover.prepare (audio.sampleRate, blockSize);
    crossover.setFrequencies (bandSplits);
    crossover.reset();

    const auto frames = (std::int64_t) audio.frames();
    const double framesPerColumn = audio.sampleRate / Waveform::columnsPerSecond;
    const auto columns = (std::size_t) std::ceil ((double) frames / framesPerColumn);

    Peaks peaks;
    for (auto& band : peaks) band.assign (columns, 0.0f);

    // The filters delay the lows by about 2 ms, which would draw every kick late.
    const std::array<std::int64_t, 3> delays { std::llround (0.0018 * audio.sampleRate), std::llround (0.0002 * audio.sampleRate), 0 };
    std::array<std::vector<float>, 2> silence;
    for (auto& s : silence) s.assign (blockSize, 0.0f);

    for (std::int64_t start = 0; start < frames + delays[0]; start += blockSize)
    {
        std::array<const float*, 2> in;

        for (std::size_t c = 0; c < 2; ++c)
        {
            const auto left = std::clamp<std::int64_t> (frames - start, 0, blockSize);
            if (left == blockSize)
            {
                in[c] = audio.channels[c].data() + start;
                continue;
            }

            std::fill (silence[c].begin(), silence[c].end(), 0.0f);
            if (left > 0) std::copy_n (audio.channels[c].begin() + start, left, silence[c].begin());
            in[c] = silence[c].data();
        }

        crossover.process (in[0], in[1], blockSize);

        for (std::size_t b = 0; b < peaks.size(); ++b)
        {
            const float* const left = crossover.band ((int) b, 0);
            const float* const right = crossover.band ((int) b, 1);
            const auto first = start - delays[b];

            for (std::int64_t i = std::max<std::int64_t> (0, -first); i < blockSize && first + i < frames;)
            {
                const auto column = (std::int64_t) ((double) (first + i) / framesPerColumn);
                const auto next = std::max (first + i + 1, (std::int64_t) std::ceil ((double) (column + 1) * framesPerColumn));
                const auto end = std::min<std::int64_t> (blockSize, std::min (next, frames) - first);
                const float peak = std::max (peakOf (left + i, left + end), peakOf (right + i, right + end));
                i = end;
                auto& held = peaks[b][std::min ((std::size_t) column, columns - 1)];
                held = std::max (held, peak * bandGains[b]);
            }
        }
    }

    for (std::size_t b = 0; b < peaks.size(); ++b)
    {
        auto& band = peaks[b];
        for (std::size_t i = columns; i-- > 0;)
            for (std::size_t back = 1; back <= std::min<std::size_t> ((std::size_t) holds[b], i); ++back) band[i] = std::max (band[i], band[i - back]);
        for (std::size_t i = 1; i < columns; ++i) band[i] = std::max (band[i], band[i - 1] * falls[b]);
    }

    return peaks;
}

/** What brings a track to full height, whatever level it was made at, as all of them play equally loud. A few
    columns may be higher, so that a single crash doesn't make the rest of the track small. */
float gainFor (const Peaks& peaks)
{
    std::vector<float> highest (peaks[0].size());
    for (std::size_t i = 0; i < highest.size(); ++i) highest[i] = std::max ({ peaks[0][i], peaks[1][i], peaks[2][i] });
    if (highest.empty()) return 1;

    const auto at = highest.begin() + (std::ptrdiff_t) ((highest.size() - 1) * 995 / 1000);
    std::nth_element (highest.begin(), at, highest.end());
    return 0.95f / std::max (*at, 0.02f);
}

std::vector<Column> columnsOf (const Peaks& peaks, float gain)
{
    std::vector<Column> columns (peaks[0].size());
    const auto byte = [gain] (float x) { return (std::uint8_t) (std::min (1.0f, x * gain) * 255.0f + 0.5f); };
    for (std::size_t i = 0; i < columns.size(); ++i) columns[i] = { byte (peaks[0][i]), byte (peaks[1][i]), byte (peaks[2][i]) };
    return columns;
}
}

std::vector<std::vector<Column>> withLevels (std::vector<Column> finest)
{
    constexpr std::size_t smallest = 256, step = 4;
    std::vector<std::vector<Column>> levels;
    levels.push_back (std::move (finest));

    while (levels.back().size() > smallest)
    {
        const auto& fine = levels.back();
        std::vector<Column> coarse ((fine.size() + step - 1) / step);

        for (std::size_t i = 0; i < fine.size(); ++i)
        {
            auto& c = coarse[i / step];
            c = { std::max (c.low, fine[i].low), std::max (c.mid, fine[i].mid), std::max (c.high, fine[i].high) };
        }

        levels.push_back (std::move (coarse));
    }

    return levels;
}

Waveform makeWaveform (const Audio& audio, const Stems* stems)
{
    Waveform wave;
    wave.seconds = (double) audio.frames() / audio.sampleRate;
    const auto peaks = measure (audio);
    const float gain = gainFor (peaks);
    wave.levels = withLevels (columnsOf (peaks, gain));

    if (stems != nullptr)
    {
        for (std::size_t s = 0; s < stems->size(); ++s)
        {
            // As long as the whole, even if the separation left a few frames out.
            auto columns = columnsOf (measure ((*stems)[s]), gain);
            columns.resize (wave.levels.front().size());
            wave.stems[s] = withLevels (std::move (columns));
        }
    }

    return wave;
}
}
