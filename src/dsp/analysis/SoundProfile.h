#pragma once

#include "dsp/analysis/BandLevels.h"
#include "dsp/analysis/PitchDetector.h"
#include <array>
#include <optional>
#include <span>
#include <vector>

/** Describing one sound, a note or a hit, in numbers, for those who can't listen to it.
    Not for the audio thread. */
namespace spritz::dsp
{
/** A slow, regular change. */
struct SoundMovement
{
    float rate = 0;                                     // Hz; 0 if it doesn't repeat
    float depth = 0;                                    // from top to bottom, in dB or octaves
};

struct SoundProfile
{
    static constexpr std::array<double, 4> centerTimes { 0.02, 0.1, 0.5, 1.0 };     // seconds after the start

    float loudness = -100;                              // loudest 400 ms, LUFS
    float truePeak = -100, crest = 0;                   // dB
    float dc = -120;                                    // dB of the steadier channel's mean
    std::optional<PitchEstimate> pitch;                 // of the part it settles on
    float strongestPartial = 0;                         // Hz

    float attack = 0;                                   // seconds from 10 to 90 % of the highest level
    std::optional<float> fallsBy20, fallsBy60;          // seconds from there until it stays that many dB lower
    float end = -120;                                   // peak of the last 10 ms, dB

    float center = 0;                                   // Hz, where the energy lies on average
    std::array<float, centerTimes.size()> centerAt {};  // 0 where it is silent
    std::array<float, BandLevels::numBands> bands {};   // third octaves from 20 Hz, dB

    SoundMovement levelMovement, centerMovement;
    float side = 0;                                     // share of the energy that mono loses, 0 to 1
    float monoLoss = 0;                                 // the same in dB
    float lowCorrelation = 1;                           // of the two channels below 120 Hz

    std::vector<double> clicks;                         // seconds
};

/** Clicks are looked for everywhere except right after an onset, given in seconds, where a jump
    is part of the sound. */
SoundProfile profileOf (std::span<const float> left, std::span<const float> right, double sampleRate, std::span<const double> onsets = {});

/** How loud each part of the ear's range is over time, at a fine, a middle and a coarse time scale. */
class SoundSpectra
{
public:
    static constexpr int numBands = 48;

    /** Everything is measured as if the sound had the same loudness, so that a louder copy is the same sound. */
    SoundSpectra (std::span<const float> left, std::span<const float> right, double sampleRate, float loudness);

    /** The mean difference in dB over the moments and bands where either can be heard. Two notes of
        one patch with random phases are up to 6 dB apart; different sounds usually 10 or more. The
        lengths should be the same: what only one of them has isn't compared. */
    friend float distance (const SoundSpectra&, const SoundSpectra&);

private:
    using Frame = std::array<float, numBands>;
    std::array<std::vector<Frame>, 3> scales;
};
}
