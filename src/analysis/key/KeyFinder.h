#pragma once

#include "analysis/key/KeyModel.h"
#include <optional>

namespace spritz::analysis
{
struct FoundKey
{
    std::optional<Key> key;                     // nothing where there are hardly any notes
    float confidence = 0;                       // 0 to 1, about how often such an answer is right
    float tuningCents = 0;                      // from A = 440 Hz
};

/** Two methods with different weaknesses: a network, if there is one, and the notes compared with the
    scales of all keys, which knows nothing about styles but listens to the bass. */
FoundKey findKey (const dsp::SampleBuffer&, KeyModel* model);
}
