#include "LinearPhaseEq.h"

namespace spritz::dsp::eq
{
namespace
{
// How much one step does. Each takes a few microseconds.
constexpr int binsPerBandStep = 256;
constexpr int binsPerCombineStep = 256;
constexpr int partitionsPerStep = 2;
constexpr int partitionsPerKernel = 16;

/** The zeroth-order modified Bessel function of the first kind. */
double bessel0 (double x)
{
    double term = 1, sum = 1;

    for (int k = 1; term > sum * 1.0e-12; ++k)
    {
        term *= (x * x) / (4.0 * k * k);
        sum += term;
    }

    return sum;
}
}

void LinearPhaseEq::prepare (double newRate, int kernelLength)
{
    sampleRate = newRate;
    length = kernelLength;
    numBins = length / 2 + 1;
    convolver.prepare (length / partitionsPerKernel, partitionsPerKernel);
    fft = std::make_unique<Fft> (length);

    for (auto& g : gains)
        g.assign ((std::size_t) numBins, 1.0f);

    for (auto& p : paths)
        p.assign ((std::size_t) length, 0.0f);

    rotated.assign ((std::size_t) length, 0.0f);
    window.resize ((std::size_t) length);
    constexpr double beta = 8.0;

    for (int i = 0; i < length; ++i)
    {
        const double x = 2.0 * i / length - 1.0;
        window[(std::size_t) i] = (float) (bessel0 (beta * std::sqrt (1.0 - x * x)) / bessel0 (beta));
    }

    // The tap at half a length either side of the center has one partner, so it would tilt
    // the phase.
    window[0] = 0;
    built = {};
}

void LinearPhaseEq::reset (std::span<const BandSettings, numBands> bands, double gainScale)
{
    convolver.reset();
    setWanted (bands, gainScale);

    for (std::size_t i = 0; i < numBands; ++i)
        built[i].hz = -1;                                       // matches nothing: rebuild it all

    stage = Stage::bands;
    band = position = 0;

    while (stage != Stage::ready)
        step();

    convolver.switchToLoaded (hasCrossPaths);
    stage = Stage::idle;
}

void LinearPhaseEq::setWanted (std::span<const BandSettings, numBands> bands, double gainScale)
{
    for (std::size_t i = 0; i < numBands; ++i)
    {
        const auto& s = bands[i];
        wanted[i] = s.on ? Target { true, s.type, s.channel, s.slope, s.hz, s.gainDb * gainScale, s.q } : Target();
    }
}

void LinearPhaseEq::update (std::span<const BandSettings, numBands> bands, double gainScale)
{
    setWanted (bands, gainScale);

    if (stage == Stage::ready)
    {
        convolver.fadeToLoaded (hasCrossPaths);
        stage = Stage::idle;
    }
    else if (stage != Stage::idle)
    {
        step();
    }
    else if (! convolver.isFading() && wanted != built)
    {
        stage = Stage::bands;
        band = position = 0;
    }
}

void LinearPhaseEq::step()
{
    switch (stage)
    {
        case Stage::bands:      stepBands(); break;
        case Stage::combine:    stepCombine(); break;
        case Stage::transform:  stepTransform(); break;
        case Stage::partition:  stepPartition(); break;
        case Stage::idle:
        case Stage::ready:      break;
    }
}

void LinearPhaseEq::stepBands()
{
    if (position == 0)
    {
        while (band < numBands && wanted[(std::size_t) band] == built[(std::size_t) band])
            ++band;

        if (band == numBands)
        {
            stage = Stage::combine;
            hasCrossPaths = std::any_of (built.begin(), built.end(), [] (const Target& t)
            {
                return t.on && (t.channel == ChannelMode::mid || t.channel == ChannelMode::side);
            });
            return;
        }

        const auto& t = built[(std::size_t) band] = wanted[(std::size_t) band];

        if (! t.on)
        {
            ++band;                                             // its gains are never read
            return;
        }

        BandSettings s;
        s.type = t.type;
        s.slope = t.slope;
        s.hz = t.hz;
        s.gainDb = t.gainDb;
        s.q = t.q;
        curve = makeCurve (s, sampleRate);
    }

    auto& g = gains[(std::size_t) band];
    const int end = std::min (numBins, position + binsPerBandStep);

    for (; position < end; ++position)
        g[(std::size_t) position] = (float) std::sqrt (curve.magnitudeSquared (position * sampleRate / length));

    if (position == numBins)
    {
        position = 0;
        ++band;
    }
}

/** Multiplies the bands' 2x2 matrices in order. */
void LinearPhaseEq::combine (int bin)
{
    float ll = 1, rr = 1, rl = 0, lr = 0;

    for (std::size_t i = 0; i < numBands; ++i)
    {
        if (! built[i].on)
            continue;

        const float g = gains[i][(std::size_t) bin];
        const float half = 0.5f * (g + 1), cross = built[i].channel == ChannelMode::mid ? half - 1 : 1 - half;

        switch (built[i].channel)
        {
            case ChannelMode::stereo:   ll *= g; rr *= g; rl *= g; lr *= g; break;
            case ChannelMode::left:     ll *= g; rl *= g; break;
            case ChannelMode::right:    rr *= g; lr *= g; break;
            case ChannelMode::mid:
            case ChannelMode::side:
            {
                const float l1 = ll, l2 = rl, r1 = lr, r2 = rr;
                ll = half * l1 + cross * r1;
                rl = half * l2 + cross * r2;
                lr = cross * l1 + half * r1;
                rr = cross * l2 + half * r2;
                break;
            }
        }
    }

    // Real spectra give symmetric responses. The Nyquist value is stored beside DC.
    const std::array<float, 4> values { ll, rr, rl, lr };

    for (std::size_t p = 0; p < 4; ++p)
    {
        if (bin == numBins - 1)
        {
            paths[p][1] = values[p];
        }
        else
        {
            paths[p][(std::size_t) (2 * bin)] = values[p];

            if (bin > 0)
                paths[p][(std::size_t) (2 * bin + 1)] = 0;
        }
    }
}

void LinearPhaseEq::stepCombine()
{
    const int end = std::min (numBins, position + binsPerCombineStep);

    for (; position < end; ++position)
        combine (position);

    if (position == numBins)
    {
        position = path = 0;
        stage = Stage::transform;
    }
}

void LinearPhaseEq::stepTransform()
{
    auto& p = paths[(std::size_t) path];
    fft->inverse (p.data(), rotated.data());

    for (int i = 0; i < length; ++i)
        p[(std::size_t) i] = rotated[(std::size_t) ((i + length / 2) & (length - 1))] * window[(std::size_t) i];

    if (++path == (hasCrossPaths ? 4 : 2))
    {
        path = 0;
        stage = Stage::partition;
    }
}

void LinearPhaseEq::stepPartition()
{
    const int size = convolver.partitionSize();

    for (int i = 0; i < partitionsPerStep; ++i)
    {
        convolver.loadPartition (path, position, paths[(std::size_t) path].data() + position * size);

        if (++position == convolver.numPartitions())
        {
            position = 0;

            if (++path == (hasCrossPaths ? 4 : 2))
            {
                path = 0;
                stage = Stage::ready;
                return;
            }
        }
    }
}
}
