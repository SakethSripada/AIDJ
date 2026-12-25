#pragma once

#include "dsp/filter/Crossover.h"
#include "engine/mixer/Blocks.h"

namespace spritz::engine::mix
{
/** Three bands that add up to a flat response, each with a gain down to true silence.

    Always in the path, also when every gain is 1: its bands turn the phase, so that fading between the
    sound with and without it would hollow it out. All decks get the same turn. */
class Isolator
{
public:
    static constexpr float lowSplit = 246, highSplit = 2484;

    void prepare (double sampleRate);
    void reset();
    void process (StereoBlock&, Ramp low, Ramp mid, Ramp high);

private:
    dsp::Crossover crossover;
};

/** A high-pass or low-pass of 24 dB per octave that can be swept through its whole range. At the end of
    the range it is off, and the sound passes untouched. */
class Sweep
{
public:
    enum class Kind { highPass, lowPass };

    explicit Sweep (Kind k) : kind (k) {}
    void prepare (double sampleRate);
    void reset();

    /** Resonance from 0 to 1 lifts the edge by up to 6 dB. */
    void process (StereoBlock&, Ramp hz, Ramp resonance);

private:
    using Coefficients = std::array<dsp::StereoSection::Coefficients, 2>;
    Coefficients design (double hz, double resonance) const;

    /** How often the filter is worked out. In between, its coefficients move in straight lines. */
    static constexpr int stride = 16;

    Kind kind;
    double sampleRate = 44100, offAt;
    std::array<dsp::StereoSection, 2> sections;
    Coefficients current;
    Fade share;
    bool isRunning = false;
};

/** The equalizer and the filters of a deck. */
class Tone
{
public:
    void prepare (double sampleRate);
    void reset();

    /** Takes its settings from the parameters of a deck. */
    void process (StereoBlock&, const std::array<Ramp, numDeckParams>&);

private:
    Isolator isolator;
    Sweep highPass { Sweep::Kind::highPass }, lowPass { Sweep::Kind::lowPass };
};
}
