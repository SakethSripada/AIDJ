#include "EqDevice.h"
#include "dsp/core/Denormals.h"

namespace spritz::dsp
{
using namespace eq;

namespace
{
constexpr std::size_t tapFrames = 32768;

float usable (float x)              { return isUsable (x) ? x : 0.0f; }

/** Two dozen +30 dB bands can go past what a float holds. */
float limited (double x)            { return (float) std::clamp (x, -1.0e6, 1.0e6); }
}

std::unique_ptr<Processor> EqDevice::create()       { return std::unique_ptr<Processor> (new EqDevice()); }

EqDevice::EqDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        setParameter (i, parameterTable()[i].defaultValue);
}

void EqDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    isLinearPhase = value (Global::phase) > 0.5f;
    latency = 0;

    for (auto& band : bands)
        band.prepare (sampleRate);

    if (isLinearPhase)
    {
        // The length in seconds decides how well it follows low frequencies.
        const int rateMultiple = sampleRate > 100000 ? 4 : sampleRate > 50000 ? 2 : 1;
        linearPhase.prepare (sampleRate, (4096 << std::lround (value (Global::linearQuality))) * rateMultiple);
        latency = linearPhase.latencySamples();

        for (auto& line : dryDelay)
            line.prepare (latency);
    }

    for (auto& tap : taps)
        tap.prepare (tapFrames);

    mix.prepare (sampleRate, 0.020);
    outputGain.prepare (sampleRate, 0.020);
    bypass.prepare (sampleRate, 0.010);
    solo.prepare (sampleRate, 0.020);
    isPrepared = true;
    reset();
}

void EqDevice::reset()
{
    if (! isPrepared)
        return;

    updateTargets();
    updateTail();
    mix.snap (mix.targetValue());
    outputGain.snap (outputGain.targetValue());
    bypass.snap (bypass.targetValue());
    solo.snap (solo.targetValue());
    tickPosition = 0;

    for (auto& band : bands)
        band.reset (gainScale(), isLinearPhase);

    if (isLinearPhase)
    {
        for (std::size_t i = 0; i < numBands; ++i)
            linearSettings[i] = bands[i].settings;

        linearPhase.reset (linearSettings, gainScale());

        for (auto& line : dryDelay)
            line.reset();
    }
}

void EqDevice::setParameter (std::size_t index, float newValue)
{
    values[index] = newValue;
    tailChanged = true;

    if (index >= numGlobals)
    {
        const auto offset = (int) index - numGlobals;
        apply (bands[(std::size_t) (offset / numPerBand)].settings, (PerBand) (offset % numPerBand), newValue);
    }
}

void EqDevice::updateTargets()
{
    mix.setTarget (value (Global::mix) * 0.01f);
    outputGain.setTarget (dbToGain (value (Global::out)));
    bypass.setTarget (value (Global::bypass) > 0.5f ? 1.0f : 0.0f);
    solo.setTarget (std::any_of (bands.begin(), bands.end(), [] (const EqBand& b) { return b.settings.solo; }) ? 1.0f : 0.0f);
}

/** The time the narrowest, lowest band takes to ring down by 100 dB. */
void EqDevice::updateTail()
{
    double longest = 0;

    for (const auto& band : bands)
        if (band.settings.on)
        {
            const double boost = hasGain (band.settings.type) ? std::pow (10.0, std::abs (band.settings.gainDb * gainScale()) / 40.0) : 1.0;
            longest = std::max (longest, 11.5 * std::max (0.5, band.settings.q * boost) / (pi * band.settings.hz));
        }

    tail.store (isLinearPhase ? 2.0 * latency / sampleRate : longest, std::memory_order_relaxed);
    tailChanged = false;
}

void EqDevice::beginTick()
{
    updateTargets();

    if (tailChanged)
        updateTail();

    for (auto& band : bands)
        band.beginTick (gainScale(), isLinearPhase);

    if (isLinearPhase)
    {
        for (std::size_t i = 0; i < numBands; ++i)
            linearSettings[i] = bands[i].settings;

        linearPhase.update (linearSettings, gainScale());
    }
}

void EqDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    Chunk sidechain;
    const bool hasSidechain = block.sidechainLeft != nullptr && block.sidechainRight != nullptr;

    for (int done = 0; done < block.numSamples;)
    {
        if (tickPosition == 0)
            beginTick();

        const int n = std::min (tickLength - tickPosition, block.numSamples - done);

        if (hasSidechain)
            for (int i = 0; i < n; ++i)
                sidechain[(std::size_t) i] = { usable (block.sidechainLeft[done + i]), usable (block.sidechainRight[done + i]) };

        processChunk (block.left + done, block.right + done, hasSidechain ? sidechain.data() : nullptr, n);
        tickPosition = (tickPosition + n) % tickLength;
        done += n;
    }
}

/** Replaces dry with a copy delayed to match. */
void EqDevice::processLinearPhase (Chunk& dry, Chunk& wet, int numSamples)
{
    std::array<float, tickLength> left, right;

    for (int i = 0; i < numSamples; ++i)
    {
        auto& x = dry[(std::size_t) i];
        left[(std::size_t) i] = (float) x.first();
        right[(std::size_t) i] = (float) x.second();
        dryDelay[0].push (left[(std::size_t) i]);
        dryDelay[1].push (right[(std::size_t) i]);
        x = { dryDelay[0].read (latency), dryDelay[1].read (latency) };
    }

    linearPhase.process (left.data(), right.data(), numSamples);

    for (int i = 0; i < numSamples; ++i)
        wet[(std::size_t) i] = { left[(std::size_t) i], right[(std::size_t) i] };
}

void EqDevice::processChunk (float* left, float* right, const Double2* sidechain, int numSamples)
{
    Chunk dry, wet;

    for (int i = 0; i < numSamples; ++i)
        dry[(std::size_t) i] = { usable (left[i]), usable (right[i]) };

    if (isLinearPhase)
        processLinearPhase (dry, wet, numSamples);
    else
        wet = dry;

    writeTap (taps[0], dry, numSamples);

    for (auto& band : bands)
        band.process (wet.data(), sidechain, numSamples);

    if (solo.isMoving() || solo.targetValue() > 0)
    {
        Chunk soloed;

        for (auto& band : bands)
            band.addSolo (dry.data(), soloed.data(), numSamples);

        for (int i = 0; i < numSamples; ++i)
            wet[(std::size_t) i] = blend (wet[(std::size_t) i], soloed[(std::size_t) i], solo.next());
    }

    for (int i = 0; i < numSamples; ++i)
    {
        auto& y = wet[(std::size_t) i];
        const Double2 x = dry[(std::size_t) i];
        y = blend (blend (x, y, mix.next()) * (double) outputGain.next(), x, bypass.next());
        left[i] = limited (y.first());
        right[i] = limited (y.second());
    }

    writeTap (taps[1], wet, numSamples);
}

void EqDevice::writeTap (AudioTap& tap, const Chunk& audio, int numSamples)
{
    if (! tap.isActive())
        return;

    std::array<AudioTap::Frame, tickLength> frames;

    for (int i = 0; i < numSamples; ++i)
        frames[(std::size_t) i] = { (float) audio[(std::size_t) i].first(), (float) audio[(std::size_t) i].second() };

    tap.write (std::span (frames).first ((std::size_t) numSamples));
}
}
