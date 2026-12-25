#pragma once

#include "dsp/analysis/BandLevels.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "dsp/dynamics/TruePeak.h"

namespace spritz::dsp
{
/** Everything that is measured about a piece of finished stereo audio, in one pass. */
class SoundMeasurement
{
public:
    void prepare (double sampleRate);
    void process (const float* left, const float* right, int numSamples);
    void finish()                               { bandLevels.finish(); }

    float loudness() const                      { return meter.integrated(); }      // LUFS
    float loudestShortTerm() const              { return shortTerm; }
    float loudnessRange() const                 { return meter.range(); }
    float truePeak() const;                                                         // dB
    float crest() const;                                                            // dB from the average to the peak

    /** Adds up like energy does and is weighted like loudness, without leaving out quiet parts. */
    double weightedEnergy() const               { return energy; }

    const BandLevels& bands() const             { return bandLevels; }

private:
    static constexpr int blockSize = 512;       // the peak meter falls back over time, so it is read often

    LoudnessMeter meter;
    TruePeakMeter peakMeter;
    BandLevels bandLevels;
    float shortTerm = LoudnessMeter::silence, highestPeak = 0, highestSample = 0;
    double energy = 0, squares = 0;
    long long samples = 0;
};
}
