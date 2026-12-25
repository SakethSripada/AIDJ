#pragma once

#include "dsp/devices/eq/EqDevice.h"
#include <algorithm>

namespace spritz::dsp::eq
{
inline void setBand (Processor& device, int band, const BandSettings& s)
{
    const auto put = [&] (PerBand p, double value) { device.setParameter (indexOf (band, p), (float) value); };
    put (PerBand::on, s.on);
    put (PerBand::type, (int) s.type);
    put (PerBand::frequency, s.hz);
    put (PerBand::gain, s.gainDb);
    put (PerBand::q, s.q);
    put (PerBand::slope, s.slope);
    put (PerBand::channel, (int) s.channel);
    put (PerBand::solo, s.solo);
    put (PerBand::dynamicRange, s.dynamicRangeDb);
    put (PerBand::threshold, s.thresholdDb);
    put (PerBand::autoThreshold, s.autoThreshold);
    put (PerBand::attack, s.attackMs);
    put (PerBand::release, s.releaseMs);
    put (PerBand::source, (int) s.source);
}

inline BandSettings band (BandType type, double hz, double gainDb = 0, double q = 0.7071)
{
    BandSettings s;
    s.on = true;
    s.type = type;
    s.hz = hz;
    s.gainDb = gainDb;
    s.q = q;
    return s;
}

inline BandSettings cut (BandType type, double hz, int decibelsPerOctave)
{
    auto s = band (type, hz);
    s.slope = (int) (std::find (std::begin (slopes), std::end (slopes), decibelsPerOctave) - std::begin (slopes));
    return s;
}
}
