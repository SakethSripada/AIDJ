#include "GateDevice.h"
#include "dsp/dynamics/GainComputer.h"
#include <utility>

namespace spritz::dsp
{
namespace
{
constexpr MeterInfo meterTable[]
{
    { "gainReduction", "Gain Reduction", Unit::decibels },
    { "inputLevel", "Input Level", Unit::decibels },
    { "outputLevel", "Output Level", Unit::decibels }
};

constexpr float expanderKneeDb = 6;
}

GateDevice::GateDevice()
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = Parameters::table[i].defaultValue;

    level.setStereoLink (1.0f);
}

std::span<const MeterInfo> GateDevice::meters() const       { return meterTable; }

float GateDevice::meterValue (std::size_t index) const
{
    switch (index)
    {
        case gainReductionMeter:    return reduction.value();
        case inputMeter:            return frame.inputDb();
        case outputMeter:           return frame.outputDb();
        default:                    return 0;
    }
}

void GateDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    latency = (int) std::lround (Parameters::lookaheadSeconds[(std::size_t) values[Parameters::lookahead]] * sampleRate);
    frame.prepare (sampleRate, latency);
    filter.prepare (sampleRate);
    level.prepare (sampleRate);
    expander.prepare (sampleRate, latency);
    motion.prepare (sampleRate);
    listenDelay.prepare (latency, maxChunk);
    reduction.prepare (sampleRate);

    for (auto* s : { &threshold, &range })
        s->prepare (sampleRate, 0.02);

    listen.prepare (sampleRate, 0.01);
    gateShare.prepare (sampleRate, 0.05);

    reset();
}

void GateDevice::reset()
{
    applyParameters();

    for (auto* s : { &threshold, &range, &listen, &gateShare })
        s->snap (s->targetValue());

    frame.reset();
    filter.reset();
    level.reset();
    expander.reset();
    listenDelay.reset();
    reduction.reset();
    motion.snap (values[Parameters::flip] >= 0.5f ? 0.0f : -range.targetValue());
    isOpen = false;
    samplesBelow = heldNotes = 0;
    wasExpanding = false;
}

void GateDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;
    applyParameters();
}

void GateDevice::applyParameters()
{
    using P = Parameters;
    threshold.setTarget (values[P::threshold]);
    range.setTarget (values[P::range]);
    listen.setTarget (values[P::sidechainListen] >= 0.5f ? 1.0f : 0.0f);
    gateShare.setTarget (isGate() ? 1.0f : 0.0f);
    motion.setTimes (values[P::attack] * 0.001, values[P::release] * 0.001);

    // It must also stay open through the lookahead, or it would shut before the sound has ended.
    holdSamples = (int) std::lround (values[P::hold] * 0.001 * sampleRate) + latency;

    DynamicsCore::Settings settings;
    const bool isUpward = (int) values[P::mode] == P::upward;
    const float ratio = values[P::ratio];
    settings.above = { values[P::threshold], reductionSlope (1.0f / ratio), expanderKneeDb, isUpward ? values[P::boost] : 0.0f };
    settings.below = { values[P::threshold], DynamicsCore::Curve::downwardExpansion (ratio), expanderKneeDb, isUpward ? 0.0f : values[P::range] };
    settings.timing.attackSeconds = values[P::attack] * 0.001;
    settings.timing.releaseSeconds = values[P::release] * 0.001;
    settings.holdSeconds = values[P::hold] * 0.001;
    expander.setSettings (settings);

    filter.setSettings ({ .highPassHz = values[P::sidechainLowCut], .lowPassHz = values[P::sidechainHighCut] });
    frame.setParameters (values[P::mix], values[P::output], values[P::bypass] >= 0.5f);
}

void GateDevice::process (Block& block)
{
    frame.process (block, [&] (EffectFrame::Chunk& chunk) { processChunk (chunk, block.events); });
}

void GateDevice::playNote (const NoteEvent& event)
{
    if (event.type == NoteEvent::Type::on)              ++heldNotes;
    else if (event.type == NoteEvent::Type::off)        heldNotes = std::max (0, heldNotes - 1);
    else if (event.type == NoteEvent::Type::allOff)     heldNotes = 0;
}

bool GateDevice::isOpenFor (float levelDb, float thresholdDb)
{
    const bool usesNotes = (int) values[Parameters::trigger] == Parameters::notes;
    const bool opens = usesNotes ? heldNotes > 0 : levelDb > thresholdDb;
    const bool staysOpen = usesNotes ? opens : levelDb >= thresholdDb - values[Parameters::hysteresis];

    if (opens || staysOpen)
        samplesBelow = 0;
    else
        samplesBelow = std::min (samplesBelow + 1, holdSamples + 1);

    isOpen = opens || (isOpen && samplesBelow <= holdSamples);
    return isOpen;
}

void GateDevice::findGateGain (const float* const* detected, const EffectFrame::Chunk& chunk, std::span<const NoteEvent> events, Ramp& gainDb)
{
    Ramp levels[2], thresholds, ranges;
    float* levelChannels[] { levels[0].data(), levels[1].data() };
    level.process (detected, levelChannels, chunk.numSamples);
    threshold.fill (thresholds.data(), chunk.numSamples);
    range.fill (ranges.data(), chunk.numSamples);

    const bool isFlipped = values[Parameters::flip] >= 0.5f;
    auto event = std::find_if (events.begin(), events.end(), [&] (auto& e) { return e.sampleOffset >= chunk.start; });

    for (int n = 0; n < chunk.numSamples; ++n)
    {
        for (; event != events.end() && event->sampleOffset <= chunk.start + n; ++event)
            playNote (*event);

        const bool open = isOpenFor (levels[0][n], thresholds[n]);
        gainDb[n] = motion.next (open, open == isFlipped ? -ranges[n] : 0.0f);
    }
}

void GateDevice::processChunk (EffectFrame::Chunk& chunk, std::span<const NoteEvent> events)
{
    const int numSamples = chunk.numSamples;
    Ramp detected[2], gainDb, share, expanded[2];
    float* detectedChannels[] { detected[0].data(), detected[1].data() };
    float* expandedChannels[] { expanded[0].data(), expanded[1].data() };

    for (std::size_t c = 0; c < 2; ++c)
        std::copy_n (chunk.sidechain[c] != nullptr ? chunk.sidechain[c] : chunk.audio[c], numSamples, detected[c].data());

    filter.process (detectedChannels, numSamples);
    listenDelay.push (detectedChannels[0], detectedChannels[1], numSamples);

    const bool isFading = gateShare.isMoving();
    gateShare.fill (share.data(), numSamples);
    findGateGain (detectedChannels, chunk, events, gainDb);

    if (const bool isExpanding = isFading || ! isGate(); ! isExpanding)
    {
        wasExpanding = false;
    }
    else
    {
        if (! std::exchange (wasExpanding, true))
            expander.reset();

        expander.process (detectedChannels, expandedChannels, numSamples);

        for (int n = 0; n < numSamples; ++n)
            gainDb[n] = share[n] * gainDb[n] - (1.0f - share[n]) * expanded[0][n];
    }

    float most = 0;

    for (int n = 0; n < numSamples; ++n)
    {
        const float gain = fastDbToGain (gainDb[n]);
        most = std::max (most, -gainDb[n]);

        for (std::size_t c = 0; c < 2; ++c)
            chunk.audio[c][n] = chunk.dry[c][n] * gain;
    }

    reduction.update (most, numSamples);

    if (listen.isMoving() || listen.targetValue() > 0.0f)
        for (int n = 0; n < numSamples; ++n)
        {
            const float amount = listen.next();

            for (std::size_t c = 0; c < 2; ++c)
                chunk.audio[c][n] += amount * (listenDelay.delayed (c)[n] - chunk.audio[c][n]);
        }
}
}
