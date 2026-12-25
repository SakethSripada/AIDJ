#pragma once

#include "dsp/Processor.h"
#include <array>

namespace spritz::dsp::filter
{
/** The parameters are stored as positions in these lists, so only ever add to the end. */
enum class Model { stateVariable, ladder, comb, formant };
enum class Type { lowPass, bandPass, highPass, notch, peak, morph };

enum class Parameter
{
    model, type, slope, cutoff, resonance, drive, morph, bass, damping, polarity,
    keyTrack, envelopeAmount, envelopeAttack, envelopeRelease, envelopeSource,
    lfoAmount, lfoShape, lfoSync, lfoRate, lfoDivision,
    mix, out, bypass, count
};

inline constexpr int numParameters = (int) Parameter::count;
inline constexpr int numTypes = 6;

std::span<const ParameterInfo> parameterTable();

/** Current values, in real units. */
class Values
{
public:
    float operator[] (Parameter p) const                { return values[(std::size_t) p]; }
    float& operator[] (Parameter p)                     { return values[(std::size_t) p]; }
    bool isOn (Parameter p) const                       { return (*this)[p] > 0.5f; }

    template <typename Choice>
    Choice choice (Parameter p) const                   { return (Choice) (int) ((*this)[p] + 0.5f); }

private:
    std::array<float, numParameters> values {};
};
}
