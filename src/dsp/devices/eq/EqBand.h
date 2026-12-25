#pragma once

#include "BandDynamics.h"
#include "BandFilter.h"
#include "dsp/control/Smoother.h"
#include <atomic>

namespace spritz::dsp::eq
{
/** One band: smooths its settings, crossfades when its shape changes, and runs its
    dynamics and solo. Works in ticks; every call covers at most the rest of one. */
class EqBand
{
public:
    /** What the user has set. Read at the start of each tick. */
    BandSettings settings;

    void prepare (double sampleRate);
    void reset (double gainScale, bool isLinearPhase);

    /** isLinearPhase leaves the filtering to someone else and keeps only the solo. */
    void beginTick (double gainScale, bool isLinearPhase);

    /** sidechain may be null. */
    void process (Double2* audio, const Double2* sidechain, int numSamples);

    /** Adds the part of the input this band acts on, if it is soloed. */
    void addSolo (const Double2* input, Double2* sum, int numSamples);
    bool isSoloAudible() const                          { return soloGain.isMoving() || soloGain.targetValue() > 0; }

    /** How far the dynamics are moving the gain, for display. Any thread. */
    float dynamicGainDb() const                         { return displayedGain.load (std::memory_order_relaxed); }

private:
    double sampleRate = 48000;
    std::array<BandFilter, 2> filters;
    std::size_t current = 0;                            // the other filter is fading out while fade < 1
    double fade = 1, fadeStep = 0;

    SoftSmoother gain, dynamicRange, octave, logQ;       // frequency and Q move in log2
    LinearSmoother soloGain;
    double scale = 1, designedGain = 0, smoothedHz = 1000, smoothedQ = 1;
    bool needsDesign = true, isIdle = true;

    BandDynamics dynamics;
    StereoSection detector;
    RampedSection soloFilter;
    StereoSection::Coefficients region;
    double peak = 0, dynamicGain = 0;
    bool isDynamic = false;
    BandType soloType = BandType::bell;
    ChannelMode soloChannel = ChannelMode::stereo;
    std::atomic<float> displayedGain { 0 };

    bool isAudible() const                              { return filters[current].shape().on || fade < 1; }
    void updateSolo();
    void updateTargets();
    void updateDynamics();
    void updateRegions (bool soloIsSounding);
    void snapToSettings();
    void detect (const Double2* audio, const Double2* sidechain, int numSamples);
};
}
