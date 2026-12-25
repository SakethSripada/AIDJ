#include "BandColumns.h"
#include <algorithm>
#include <cmath>

namespace spritz::ui
{
namespace
{
using Level = std::vector<analysis::Waveform::Column>;

struct Peak { float low = 0, mid = 0, high = 0; };

/** The highest of some columns, or between two of them if there is less than one to a pixel. */
Peak peakOf (const Level& level, double from, double to)
{
    const auto size = (long long) level.size();

    if (to - from < 1.0)
    {
        const double at = (from + to) / 2.0 - 0.5, whole = std::floor (at);
        const auto i = (long long) whole;
        const auto f = (float) (at - whole);
        const auto get = [&] (long long n) { return n >= 0 && n < size ? level[(std::size_t) n] : analysis::Waveform::Column(); };
        const auto a = get (i), b = get (i + 1);
        const auto between = [f] (int x, int y) { return ((float) x * (1.0f - f) + (float) y * f) / 255.0f; };
        return { between (a.low, b.low), between (a.mid, b.mid), between (a.high, b.high) };
    }

    int low = 0, mid = 0, high = 0;
    const auto last = std::min (size, (long long) std::ceil (to));
    for (auto n = std::max (0ll, (long long) std::floor (from)); n < last; ++n)
    {
        const auto& c = level[(std::size_t) n];
        low = std::max (low, (int) c.low);
        mid = std::max (mid, (int) c.mid);
        high = std::max (high, (int) c.high);
    }

    return { (float) low / 255.0f, (float) mid / 255.0f, (float) high / 255.0f };
}

/** Peaks of stems don't add up to the peak of the whole. Their powers nearly do, so the whole is scaled
    by how much power is left, and with every stem at full level it is exactly the whole. */
Peak withStems (Peak all, const std::array<Peak, numStems>& parts, const std::array<float, numStems>& gains)
{
    const auto left = [&] (float Peak::* band)
    {
        float sum = 0, heard = 0;
        for (std::size_t s = 0; s < parts.size(); ++s)
        {
            const float power = parts[s].*band * parts[s].*band;
            sum += power;
            heard += power * gains[s] * gains[s];
        }
        return sum > 0.0f ? std::sqrt (heard / sum) : 1.0f;
    };

    return { all.low * left (&Peak::low), all.mid * left (&Peak::mid), all.high * left (&Peak::high) };
}
}

void BandColumns::clear (std::size_t width)
{
    for (auto* band : { &low, &mid, &high }) band->assign (width, 0.0f);
}

void BandColumns::addWhole (const analysis::Waveform& wave, std::size_t width)
{
    clear (width);
    if (wave.levels.empty() || width == 0) return;

    // Fine enough to still have the gaps between the beats in it.
    const auto& level = wave.levels[std::min<std::size_t> (2, wave.levels.size() - 1)];
    float highest = 0.0f;

    for (std::size_t x = 0; x < width; ++x)
    {
        const auto from = x * level.size() / width, to = std::min (level.size(), std::max (from + 1, (x + 1) * level.size() / width));
        float sums[3] {};
        for (auto i = from; i < to; ++i) { sums[0] += level[i].low; sums[1] += level[i].mid; sums[2] += level[i].high; }
        const auto count = 255.0f * (float) std::max<std::size_t> (1, to - from);
        low[x] = sums[0] / count;
        mid[x] = sums[1] / count;
        high[x] = sums[2] / count;
        highest = std::max ({ highest, low[x], mid[x], high[x] });
    }

    if (highest <= 0.0f) return;
    for (auto* band : { &low, &mid, &high }) for (auto& v : *band) v *= 0.96f / highest;
}

void BandColumns::add (const analysis::Waveform& wave, int first, int count, double start, double secondsPerPixel, const SoundGains& gains, int stem)
{
    if (wave.levels.empty() || ! (secondsPerPixel > 0.0)) return;

    // The coarsest level that still has a column for every pixel.
    std::size_t level = 0;
    double columnsPerPixel = secondsPerPixel * analysis::Waveform::columnsPerSecond;
    while (columnsPerPixel >= 4.0 && level + 1 < wave.levels.size())
    {
        columnsPerPixel /= 4.0;
        ++level;
    }

    const auto& stems = wave.stems;
    const bool hasStems = std::all_of (stems.begin(), stems.end(), [&] (auto& s) { return s.size() > level; });
    if (stem >= 0 && ! hasStems) return;
    const auto& source = stem >= 0 ? stems[(std::size_t) stem][level] : wave.levels[level];
    const bool mixes = stem < 0 && hasStems && ! gains.hasAllStems();
    const float whole = stem >= 0 ? gains.stems[(std::size_t) stem] : 1.0f;

    const auto raster = std::round (start / secondsPerPixel);
    const int from = std::max (0, -first), to = std::min (count, (int) low.size() - first);

    for (int i = from; i < to; ++i)
    {
        const double at = (raster + (double) i) * columnsPerPixel;
        auto peak = peakOf (source, at, at + columnsPerPixel);

        if (mixes)
        {
            std::array<Peak, numStems> parts;
            for (std::size_t s = 0; s < parts.size(); ++s) parts[s] = peakOf (stems[s][level], at, at + columnsPerPixel);
            peak = withStems (peak, parts, gains.stems);
        }

        const auto x = (std::size_t) (first + i);
        low[x] = peak.low * gains.low * whole;
        mid[x] = peak.mid * gains.mid * whole;
        high[x] = peak.high * gains.high * whole;
    }
}
}
