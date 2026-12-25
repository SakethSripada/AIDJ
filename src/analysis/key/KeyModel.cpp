#include "KeyModel.h"
#include "analysis/models/ModelFiles.h"
#include <algorithm>
#include <cmath>

namespace spritz::analysis
{
Result<KeyModel> KeyModel::load (const std::string& folder)
{
    auto network = Network::load (pathOf (folder, fileName), { .threads = 1 });
    if (! network) return network.error();
    return KeyModel (std::move (*network));
}

Result<KeyOdds> KeyModel::listen (const NoteSpectrum& notes)
{
    // The network halves the time three times, and has to have something left.
    if (notes.frames < 16) return Error { "This is too short to have a key." };
    const auto result = network.run ({ { "cqt", { 1, 1, NoteSpectrum::numBins, (std::int64_t) notes.frames }, notes.values } }, { "logits" });
    if (! result) return result.error();

    const auto& logits = result->front().values;
    KeyOdds odds;
    if (logits.size() != odds.likely.size()) return Error { "The key model gave something else than keys. The file is probably damaged." };

    // Its keys are in the order of the Camelot wheel, 1A to 12A and 1B to 12B.
    const float highest = *std::max_element (logits.begin(), logits.end());
    float sum = 0;
    for (float x : logits) sum += std::exp (x - highest);

    for (std::size_t i = 0; i < odds.likely.size(); ++i)
        odds.likely[i] = std::exp (logits[(std::size_t) (KeyOdds::keyAt (i).wheelNumber() - 1) + (i < 12 ? 0 : 12)] - highest) / sum;

    return odds;
}
}
