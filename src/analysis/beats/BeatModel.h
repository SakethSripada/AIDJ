#pragma once

#include "analysis/beats/BeatLine.h"
#include "analysis/beats/MelSpectrogram.h"
#include "analysis/models/Network.h"
#include <functional>
#include <string>

namespace spritz::analysis
{
/** How sure the model is of a beat and of the first beat of a bar at each frame of a spectrogram: the
    logarithm of the odds, above 0 where it is more likely than not. */
struct BeatOdds
{
    std::vector<float> beat, downbeat;
};

/** "Beat This!" by Foscarin, Schlueter and Widmer (ISMIR 2024), whose code and weights are under the MIT
    license. It hears where people would tap, which is near the beat but not on it. */
class BeatModel
{
public:
    static constexpr const char* fileName = "beat_this_small1.onnx";

    /** Its beats come about this much after the attack, in seconds, but can also be 40 ms early. */
    static constexpr double lag = 0.008;

    static Result<BeatModel> load (const std::string& folder);

    /** `keepGoing` gets the part that is done and returns false to stop, which is an error. */
    Result<BeatOdds> listen (const MelSpectrogram&, const std::function<bool (double)>& keepGoing);

private:
    explicit BeatModel (Network n) : network (std::move (n)) {}
    Network network;
};

/** The peaks of the odds above a threshold, between frames too. Not numbered; the weight is the probability. */
std::vector<HeardBeat> peaksOf (std::span<const float> odds, float threshold = 0);
}
