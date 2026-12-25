#include "FilterDevice.h"
#include "dsp/core/Denormals.h"

namespace spritz::dsp
{
using namespace filter;

namespace
{
constexpr std::array<MeterInfo, 1> meterTable { { { "cutoffNow", "Modulated Cutoff", Unit::hertz } } };

Double2 usable (float left, float right)
{
    return { isUsable (left) ? left : 0.0f, isUsable (right) ? right : 0.0f };
}
}

std::unique_ptr<Processor> FilterDevice::create()   { return std::unique_ptr<Processor> (new FilterDevice()); }

FilterDevice::FilterDevice()
{
    for (std::size_t i = 0; i < numParameters; ++i)
        setParameter (i, parameterTable()[i].defaultValue);
}

std::span<const MeterInfo> FilterDevice::meters() const     { return meterTable; }

void FilterDevice::prepare (const Setup& setup)
{
    const double rate = setup.sampleRate;
    model = values.choice<Model> (Parameter::model);
    drive.prepare (2.0 * rate, 2 * tickLength);
    halfband = HalfbandRoundTrip (rate, 0.5 * drive.latencySamples());
    latency = model == Model::stateVariable ? 0 : halfband.latency;
    modulator.prepare (rate);
    stateVariable.prepare (rate, tickLength);
    ladder.prepare (2.0 * rate, 2 * tickLength);
    comb.prepare (2.0 * rate, 2 * tickLength);
    formant.prepare (2.0 * rate, 2 * tickLength);

    for (auto& line : bypassDelay)
        line.prepare (latency);

    mix.prepare (rate, 0.020);
    outputGain.prepare (rate, 0.020);
    bypass.prepare (rate, 0.010);
    isPrepared = true;
    reset();
}

void FilterDevice::reset()
{
    if (! isPrepared)
        return;

    updateTargets();
    mix.snap (mix.targetValue());
    outputGain.snap (outputGain.targetValue());
    bypass.snap (bypass.targetValue());
    modulator.reset (values);
    stateVariable.reset (values);
    drive.reset (values);
    ladder.reset (values);
    comb.reset (values);
    formant.reset (values);
    upsampler.reset();
    wetDownsampler.reset();
    dryDownsampler.reset();

    for (auto& line : bypassDelay)
        line.reset();

    tickPosition = 0;
    isSettled = false;
    lastHz = values[Parameter::cutoff];
}

void FilterDevice::updateTargets()
{
    mix.setTarget (values[Parameter::mix] * 0.01f);
    outputGain.setTarget (dbToGain (values[Parameter::out]));
    bypass.setTarget (values.isOn (Parameter::bypass) ? 1.0f : 0.0f);
}

void FilterDevice::setParameter (std::size_t index, float value)
{
    values[(Parameter) index] = value;
    isSettled = false;
}

bool FilterDevice::beginModelTick()
{
    switch (model)
    {
        case Model::stateVariable:  return stateVariable.beginTick (values);
        case Model::ladder:         return ladder.beginTick (values);
        case Model::comb:           return comb.beginTick (values);
        case Model::formant:        return formant.beginTick (values);
    }

    return false;
}

void FilterDevice::beginTick()
{
    if (isSettled)
        return;

    updateTargets();
    const bool modulatorMoves = modulator.beginTick (values), modelMoves = beginModelTick();
    const bool driveMoves = drive.beginTick (values);
    isSettled = ! modulatorMoves && ! modelMoves && ! driveMoves;
}

void FilterDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    modulator.beginBlock (block.transport, values);
    auto event = block.events.begin();

    const auto takeEventsUpTo = [&] (int offset)
    {
        for (; event != block.events.end() && event->sampleOffset <= offset; ++event)
            if (event->type == NoteEvent::Type::on || event->type == NoteEvent::Type::slide)
            {
                modulator.setNote (event->pitch);
                isSettled = false;
            }
    };

    const bool hasSidechain = block.sidechainLeft != nullptr && block.sidechainRight != nullptr;

    for (int done = 0; done < block.numSamples;)
    {
        if (tickPosition == 0)
        {
            takeEventsUpTo (done);
            beginTick();
        }

        const int n = std::min (tickLength - tickPosition, block.numSamples - done);
        Chunk sidechain {};

        if (hasSidechain)
            for (int i = 0; i < n; ++i)
                sidechain[(std::size_t) i] = usable (block.sidechainLeft[done + i], block.sidechainRight[done + i]);

        processChunk (block.left + done, block.right + done, sidechain.data(), n);
        tickPosition = (tickPosition + n) % tickLength;
        done += n;
    }

    // Anything left counts from the next tick, which is in the next block.
    takeEventsUpTo (block.numSamples);
    displayedCutoff.store ((float) lastHz, std::memory_order_relaxed);
    tail.store (model == Model::comb ? comb.tailSeconds() : 2.0, std::memory_order_relaxed);
}

/** Leaves the dry signal delayed exactly as the wet one is, phase shift included. */
template <typename ModelType>
void FilterDevice::runOversampled (ModelType& filterModel, const double* hz, Chunk& dry, Chunk& wet, int numSamples)
{
    const bool needsDry = mix.isMoving() || mix.targetValue() < 1.0f;

    for (std::size_t i = 0; i < (std::size_t) numSamples; ++i)
    {
        auto undriven = upsampler.process (dry[i], halfband);
        const auto driven = drive.process (undriven);
        const Double2 first = filterModel.process (driven[0], ModelType::interpolatesCutoff ? 0.5 * (lastHz + hz[i]) : hz[i]);
        const Double2 second = filterModel.process (driven[1], hz[i]);
        lastHz = hz[i];
        wet[i] = wetDownsampler.process (first, second, halfband);

        if (needsDry)
            dry[i] = dryDownsampler.process (undriven[0], undriven[1], halfband);
    }
}

void FilterDevice::processChunk (float* left, float* right, const Double2* sidechain, int numSamples)
{
    Chunk dry, wet, untouched;
    std::array<double, tickLength> hz;
    const auto count = (std::size_t) numSamples;

    for (std::size_t i = 0; i < count; ++i)
    {
        untouched[i] = dry[i] = usable (left[i], right[i]);

        if (latency > 0)
        {
            bypassDelay[0].push ((float) dry[i].first());
            bypassDelay[1].push ((float) dry[i].second());
            untouched[i] = { bypassDelay[0].read (latency), bypassDelay[1].read (latency) };
        }
    }

    modulator.render (values.isOn (Parameter::envelopeSource) ? sidechain : dry.data(), hz.data(), numSamples);

    switch (model)
    {
        case Model::stateVariable:
            wet = dry;
            stateVariable.process (wet.data(), hz.data(), numSamples);
            lastHz = hz[count - 1];
            break;

        case Model::ladder:     runOversampled (ladder, hz.data(), dry, wet, numSamples); break;
        case Model::comb:       runOversampled (comb, hz.data(), dry, wet, numSamples); break;
        case Model::formant:    runOversampled (formant, hz.data(), dry, wet, numSamples); break;
    }

    for (std::size_t i = 0; i < count; ++i)
    {
        const Double2 y = blend (blend (dry[i], wet[i], mix.next()) * (double) outputGain.next(), untouched[i], bypass.next());
        left[i] = (float) y.first();
        right[i] = (float) y.second();
    }
}
}
