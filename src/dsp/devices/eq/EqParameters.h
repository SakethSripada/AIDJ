#pragma once

#include "EqTypes.h"
#include "dsp/Processor.h"

namespace spritz::dsp::eq
{
/** Parameters that apply to the whole device, in table order. The bands follow. */
enum class Global { phase, linearQuality, gainScale, mix, out, bypass, count };

/** Every band's parameters, in table order. */
enum class PerBand
{
    on, type, frequency, gain, q, slope, channel, solo,
    dynamicRange, threshold, autoThreshold, attack, release, source, count
};

inline constexpr int numGlobals = (int) Global::count;
inline constexpr int numPerBand = (int) PerBand::count;
inline constexpr int numParameters = numGlobals + numBands * numPerBand;

/** Ids are "phase", "mix" and so on, then "b1.freq", "b1.gain" up to "b24.detector". */
std::span<const ParameterInfo> parameterTable();

/** "b1.dynamicGain" and so on, one for each band. */
std::span<const MeterInfo> meterTable();

constexpr std::size_t indexOf (Global p)                { return (std::size_t) p; }
constexpr std::size_t indexOf (int band, PerBand p)     { return (std::size_t) (numGlobals + band * numPerBand + (int) p); }

/** Stores a parameter value in the settings it belongs to. */
void apply (BandSettings&, PerBand, float value);

/** A band as described by a full set of parameter values, for drawing its curve. */
BandSettings bandFromValues (std::span<const float> values, int band);
}
