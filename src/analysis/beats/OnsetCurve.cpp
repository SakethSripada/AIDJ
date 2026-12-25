#include "OnsetCurve.h"
#include "dsp/filter/Svf.h"
#include <cstdint>

namespace spritz::analysis
{
namespace
{
constexpr std::size_t window = 12;              // frames on either side, 3 ms

struct Band { double lowest, highest, weight; };
constexpr Band thump { 30, 100, 1.0 };
constexpr Band bands[] { { 30, 180, 1.0 }, { 180, 2500, 0.7 }, { 2500, 12000, 1.0 } };

/** The energy of a band up to each frame. The filters only look back, so nothing shows before it is heard. */
std::vector<double> energyUpTo (std::span<const float> mono, double sampleRate, const Band& band, std::size_t frames)
{
    using Coefficients = dsp::Svf::Coefficients;
    const double flat = std::sqrt (0.5);
    const auto lowCut = Coefficients::highPass (band.lowest, flat, sampleRate), highCut = Coefficients::lowPass (band.highest, flat, sampleRate);
    dsp::Svf first, second;
    std::vector<double> result (frames + 1);
    std::size_t n = 0;
    double sum = 0;

    for (std::size_t f = 1; f <= frames; ++f)
    {
        const auto end = std::min (mono.size(), (std::size_t) std::llround ((double) f / OnsetCurve::rate * sampleRate));

        for (; n < end; ++n)
        {
            const double x = second.process (first.process (mono[n], lowCut), highCut);
            sum += x * x;
        }

        result[f] = sum;
    }

    return result;
}

void addAttacks (const std::vector<double>& energy, double weight, std::vector<float>& curve)
{
    const auto count = curve.size();
    std::vector<float> after (count);
    for (std::size_t i = 0; i + window < count; ++i) after[i] = (float) (energy[i + window] - energy[i]);

    auto sorted = after;
    const auto nearTop = sorted.begin() + (std::ptrdiff_t) (0.95 * (double) (count - 1));
    std::nth_element (sorted.begin(), nearTop, sorted.end());
    const float loudest = *std::max_element (nearTop, sorted.end());
    if (loudest <= 0) return;

    // Without a floor, the first breath of noise after silence would count for more than any kick.
    const float floor = 1.0e-4f * *nearTop + 1.0e-7f * loudest;

    for (std::size_t i = 0; i < count; ++i)
    {
        const float before = i >= window ? after[i - window] : (float) energy[i];
        if (after[i] > before) curve[i] += (float) weight * std::log ((floor + after[i]) / (floor + before)) * std::sqrt (after[i] / loudest);
    }
}

/** How much more bass there is in the 50 ms after each moment than in the 50 ms before. Changes slowly, so
    it says which attacks are kicks but not where they are. */
std::vector<float> bassRises (const std::vector<double>& energy, std::size_t count)
{
    constexpr std::size_t reach = 200;
    std::vector<float> rises (count);

    for (std::size_t i = 0; i < count; ++i)
    {
        const double here = energy[i], after = energy[std::min (i + reach, count - 1)] - here, before = here - energy[i - std::min (i, reach)];
        rises[i] = (float) std::max (0.0, std::sqrt (std::max (0.0, after)) - std::sqrt (std::max (0.0, before)));
    }

    auto sorted = rises;
    const auto nearTop = sorted.begin() + (std::ptrdiff_t) (0.995 * (double) (count - 1));
    std::nth_element (sorted.begin(), nearTop, sorted.end());
    const float usual = *nearTop;
    for (auto& r : rises) r = usual > 0 ? std::min (1.0f, r / usual) : 0.0f;
    return rises;
}
}

OnsetCurve OnsetCurve::of (std::span<const float> mono, double sampleRate)
{
    OnsetCurve result;
    const auto frames = (std::size_t) ((double) mono.size() / sampleRate * rate);
    if (frames <= 2 * window) return result;
    result.all.resize (frames + 1);

    for (auto& band : bands) addAttacks (energyUpTo (mono, sampleRate, band, frames), band.weight, result.all);
    result.kicks = bassRises (energyUpTo (mono, sampleRate, thump, frames), frames + 1);
    return result;
}

OnsetCurve::Peak OnsetCurve::peakNear (const std::vector<float>& curve, double seconds, double reach)
{
    const std::int64_t last = (std::int64_t) curve.size() - 2, center = std::llround (seconds * rate), width = std::llround (reach * rate);
    const std::int64_t from = std::max<std::int64_t> (center - width, 1), to = std::min (center + width, last);
    if (to < from) return { seconds, 0 };

    const auto best = std::max_element (curve.begin() + from, curve.begin() + to + 1);
    const double a = *(best - 1), b = *best, c = *(best + 1), bend = a - 2 * b + c;
    const double between = bend < 0 ? std::clamp (0.5 * (a - c) / bend, -0.5, 0.5) : 0.0;
    return { ((double) (best - curve.begin()) + between) / rate, (float) b };
}
}
