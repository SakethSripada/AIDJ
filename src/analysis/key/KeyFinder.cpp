#include "KeyFinder.h"
#include "dsp/analysis/KeyDetector.h"
#include <algorithm>
#include <cmath>

namespace aidj::analysis
{
FoundKey findKey (const dsp::SampleBuffer& sound, KeyModel* model)
{
    const auto scales = dsp::detectKey (sound);
    if (! scales) return {};

    FoundKey found { Key { scales->root, scales->isMinor }, 0.35f + 0.35f * scales->confidence, (float) scales->tuning };
    if (model == nullptr) return found;

    auto odds = model->listen (NoteSpectrum::of (sound));
    if (! odds) return found;

    // The key that the scales prefer gets the more weight the clearer it is there.
    auto& likely = odds->likely;
    likely[KeyOdds::indexOf (*found.key)] *= std::exp (0.5f + 1.5f * scales->confidence);
    float sum = 0;
    for (float x : likely) sum += x;

    const auto best = std::max_element (likely.begin(), likely.end());
    found.key = KeyOdds::keyAt ((std::size_t) (best - likely.begin()));
    found.confidence = *best / sum;
    return found;
}
}
