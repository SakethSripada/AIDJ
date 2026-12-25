#include "KeyFinder.h"
#include "analysis/key/ScaleMatch.h"
#include "dsp/analysis/KeyDetector.h"
#include <algorithm>
#include <cmath>
#include <functional>

namespace spritz::analysis
{
namespace
{
std::size_t highestOf (const auto& values)      { return (std::size_t) (std::max_element (values.begin(), values.end()) - values.begin()); }

/** The scales alone. How far the best key is ahead of the next says how clear it is. */
void decideByScales (const ScaleMatch& scales, FoundKey& found)
{
    auto sorted = scales.scores;
    std::sort (sorted.begin(), sorted.end(), std::greater());
    constexpr double leastLike = 0.5;
    if (sorted[0] < leastLike) return;

    found.key = KeyOdds::keyAt (highestOf (scales.scores));
    found.confidence = (float) (0.35 + std::clamp (sorted[0] - sorted[1], 0.0, 0.3));
}

/** Both. The network knows styles, the scales are better at telling a minor key from its relative major. */
void decideByBoth (const ScaleMatch& scales, const KeyOdds& odds, FoundKey& found)
{
    constexpr double sayOfScales = 4;
    const auto weighted = [&] (double say)
    {
        std::array<double, 24> likely {};
        double sum = 0;
        for (std::size_t i = 0; i < likely.size(); ++i) { likely[i] = (odds.likely[i] + 1.0e-4) * std::exp (say * scales.scores[i]); sum += likely[i]; }
        for (auto& x : likely) x /= sum;
        return likely;
    };

    const auto best = highestOf (weighted (sayOfScales));
    found.key = KeyOdds::keyAt (best);
    // The two aren't independent, so agreeing makes them less sure than the product of their odds.
    found.confidence = (float) weighted (sayOfScales / 2)[best];
}
}

FoundKey findKey (const dsp::SampleBuffer& sound, KeyModel* model)
{
    // Everything here expects notes at the pitches of a piano, so music between them is moved there first.
    constexpr double isTuned = 12;
    auto notes = NoteSpectrum::of (sound);
    auto scales = ScaleMatch::of (notes);
    double tuning = scales.tuningCents;
    if (std::abs (tuning) > isTuned)
    {
        notes = NoteSpectrum::of (sound, tuning);
        if (const auto moved = ScaleMatch::of (notes); moved.clarity > scales.clarity) scales = moved;
        else { notes = NoteSpectrum::of (sound); tuning = 0; }
    }

    constexpr double leastClarity = 0.006, enough = 0.02;
    if (scales.clarity < leastClarity) return {};

    // The spectrum has a bin for each quarter tone. Where notes are clear enough, their partials say more.
    const auto partials = dsp::detectKey (sound);
    FoundKey found;
    found.tuningCents = (float) (partials ? partials->tuning : tuning);

    const auto odds = model != nullptr ? model->listen (notes) : Result<KeyOdds> (Error {});
    if (odds) decideByBoth (scales, *odds, found);
    else      decideByScales (scales, found);

    found.confidence *= (float) std::min (1.0, scales.clarity / enough);
    return found;
}
}
