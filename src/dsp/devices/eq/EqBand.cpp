#include "EqBand.h"

namespace spritz::dsp::eq
{
namespace
{
constexpr double fadeSeconds = 0.010, soloSeconds = 0.020, smoothingSeconds = 0.008;

BandShape shapeOf (const BandSettings& s, bool isLinearPhase)
{
    // An off band is always the same shape, so changing its settings costs nothing.
    if (! s.on || isLinearPhase)
        return {};

    const bool isCut = s.type == BandType::lowCut || s.type == BandType::highCut;
    return { true, s.type, isCut ? s.slope : 0, s.channel };
}

/** The part of the spectrum a band acts on, for its detector and for soloing it. */
StereoSection::Coefficients regionOf (BandType type, double hz, double q, double sampleRate)
{
    const double g = std::tan (pi * std::min (hz, highestFrequency (sampleRate)) / sampleRate);
    constexpr double flat = std::numbers::sqrt2;

    switch (type)
    {
        case BandType::lowShelf:
        case BandType::lowCut:      return StereoSection::Coefficients::fromSvf (g, flat, 0, 0, 1);
        case BandType::highShelf:
        case BandType::highCut:     return StereoSection::Coefficients::fromSvf (g, flat, 1, 0, 0);
        case BandType::tilt:        return {};
        case BandType::bell:
        case BandType::notch:
        case BandType::bandPass:
        case BandType::allPass:     break;
    }

    return StereoSection::Coefficients::fromSvf (g, 1 / q, 0, 1 / q, 0);
}
}

void EqBand::prepare (double newRate)
{
    sampleRate = newRate;
    const double tickRate = sampleRate / tickLength;

    for (auto* smoother : { &gain, &dynamicRange, &octave, &logQ })
        smoother->prepare (tickRate, smoothingSeconds);

    soloGain.prepare (sampleRate, soloSeconds);
    dynamics.prepare (tickRate);
    fadeStep = 1.0 / (fadeSeconds * sampleRate);
}

void EqBand::reset (double gainScale, bool isLinearPhase)
{
    scale = gainScale;
    snapToSettings();
    soloGain.snap (settings.solo ? 1.0f : 0.0f);
    dynamics.reset();
    detector.reset();
    soloFilter.reset();
    peak = 0;
    fade = 1;
    isIdle = false;

    for (auto& filter : filters)
        filter.start ({});

    // Leaves the first tick nothing to fade.
    filters[current].start (shapeOf (settings, isLinearPhase));
}

void EqBand::snapToSettings()
{
    updateTargets();

    for (auto* smoother : { &gain, &dynamicRange, &octave, &logQ })
        smoother->snap (smoother->targetValue());

    soloType = settings.type;
    soloChannel = settings.channel;
    dynamicGain = 0;
    isDynamic = false;
    needsDesign = true;
}

void EqBand::updateTargets()
{
    const bool canMove = settings.on && hasGain (settings.type);
    gain.setTarget (settings.gainDb * scale);
    dynamicRange.setTarget (canMove ? settings.dynamicRangeDb * scale : 0.0);
    octave.setTarget (std::log2 (settings.hz));
    logQ.setTarget (std::log2 (settings.q));
}

void EqBand::updateSolo()
{
    // The solo has one filter, so it dips to silence to change what that filter is.
    const bool isStale = soloType != settings.type || soloChannel != settings.channel;

    if (isStale && ! isSoloAudible())
    {
        soloType = settings.type;
        soloChannel = settings.channel;
        needsDesign = true;
    }

    soloGain.setTarget (settings.solo && soloType == settings.type && soloChannel == settings.channel ? 1.0f : 0.0f);
}

void EqBand::beginTick (double gainScale, bool isLinearPhase)
{
    scale = gainScale;
    const bool wasSoloAudible = isSoloAudible();
    updateSolo();
    const auto wanted = shapeOf (settings, isLinearPhase);

    if (! wanted.on && ! isAudible() && ! isSoloAudible())
    {
        isIdle = true;
        displayedGain.store (0, std::memory_order_relaxed);
        return;
    }

    if (isIdle)
        snapToSettings();

    isIdle = false;

    // A change during a fade waits for it to end.
    if (fade >= 1 && wanted != filters[current].shape())
    {
        current = 1 - current;
        filters[current].start (wanted);
        fade = 0;
        needsDesign = true;
    }

    updateTargets();
    const bool regionMoves = needsDesign || octave.isMoving() || logQ.isMoving();
    needsDesign |= regionMoves || gain.isMoving();
    updateDynamics();

    if (regionMoves)
    {
        smoothedHz = std::exp2 (octave.next());
        smoothedQ = std::exp2 (logQ.next());
        updateRegions (wasSoloAudible);
    }

    auto smoothed = settings;
    smoothed.gainDb = gain.next() + dynamicGain;
    smoothed.hz = smoothedHz;
    smoothed.q = smoothedQ;

    if (! needsDesign && smoothed.gainDb == designedGain)
        return;

    for (auto& filter : filters)
        filter.design (smoothed, sampleRate);

    designedGain = smoothed.gainDb;
    needsDesign = false;
}

void EqBand::updateRegions (bool soloIsSounding)
{
    region = regionOf (settings.type, smoothedHz, smoothedQ, sampleRate);
    const auto soloRegion = soloType == settings.type ? region : regionOf (soloType, smoothedHz, smoothedQ, sampleRate);

    if (soloIsSounding)
        soloFilter.rampTo (soloRegion);
    else
        soloFilter.snap (soloRegion);
}

void EqBand::updateDynamics()
{
    const bool wasDynamic = isDynamic;
    auto smoothed = settings;
    smoothed.dynamicRangeDb = dynamicRange.next();
    isDynamic = smoothed.dynamicRangeDb != 0 || dynamicRange.isMoving();

    if (isDynamic && ! wasDynamic)
    {
        detector.reset();
        dynamics.reset();
        peak = 0;
    }

    dynamicGain = isDynamic ? dynamics.nextGainDb (peak, smoothed) : 0.0;
    peak = 0;
    displayedGain.store ((float) dynamicGain, std::memory_order_relaxed);
}

void EqBand::detect (const Double2* audio, const Double2* sidechain, int numSamples)
{
    const auto* source = settings.source == DetectorSource::external ? sidechain : audio;

    if (source == nullptr)
        return;

    const auto channel = settings.channel;
    const bool rotates = channel == ChannelMode::mid || channel == ChannelMode::side;
    Double2 highest;

    for (int i = 0; i < numSamples; ++i)
        highest = max (highest, abs (detector.process (rotates ? rotateMidSide (source[i]) : source[i], region)));

    if (channel != ChannelMode::right && channel != ChannelMode::side)
        peak = std::max (peak, highest.first());

    if (channel != ChannelMode::left && channel != ChannelMode::mid)
        peak = std::max (peak, highest.second());
}

void EqBand::process (Double2* audio, const Double2* sidechain, int numSamples)
{
    if (! isAudible())
        return;

    if (isDynamic)
        detect (audio, sidechain, numSamples);

    if (fade >= 1)
    {
        filters[current].process (audio, numSamples);
        return;
    }

    std::array<Double2, tickLength> previous;
    std::copy_n (audio, numSamples, previous.begin());
    filters[1 - current].process (previous.data(), numSamples);
    filters[current].process (audio, numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        fade = std::min (1.0, fade + fadeStep);
        audio[i] = previous[(std::size_t) i] + (audio[i] - previous[(std::size_t) i]) * fade;
    }
}

void EqBand::addSolo (const Double2* input, Double2* sum, int numSamples)
{
    if (! isSoloAudible())
    {
        soloFilter.reset();
        return;
    }

    std::array<Double2, tickLength> part;
    std::copy_n (input, numSamples, part.begin());
    soloFilter.process (part.data(), numSamples);

    for (int i = 0; i < numSamples; ++i)
    {
        const Double2 y = part[(std::size_t) i] * (double) soloGain.next();

        switch (soloChannel)
        {
            case ChannelMode::stereo:   sum[i] += y; break;
            case ChannelMode::left:     sum[i] += Double2 (y.first(), 0); break;
            case ChannelMode::right:    sum[i] += Double2 (0, y.second()); break;
            case ChannelMode::mid:      sum[i] += rotateMidSide ({ rotateMidSide (y).first(), 0 }); break;
            case ChannelMode::side:     sum[i] += rotateMidSide ({ 0, rotateMidSide (y).second() }); break;
        }
    }
}
}
