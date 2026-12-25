#include "ModulationDevice.h"
#include "dsp/core/Denormals.h"

namespace spritz::dsp
{
using namespace modulation;

namespace
{
constexpr MeterInfo meterTable[]
{
    { "position", "Position" },
    { "drum", "Drum Position" }
};
}

ModulationDevice::ModulationDevice()
{
    for (std::size_t i = 0; i < table.size(); ++i)
        setParameter (i, table[i].defaultValue);
}

std::span<const MeterInfo> ModulationDevice::meters() const     { return meterTable; }

void ModulationDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    latency = (int) SincDelayLine::minInterpolatedDelay;
    if (values[throughZero] >= 0.5f) latency += (int) std::lround (throughZeroSeconds * sampleRate);

    for (auto& slot : slots)
        for (auto* movement : slot.all())
            movement->prepare (sampleRate, latency);

    for (auto* pair : { &input, &highs, &wet, &nextWet })
        for (auto& side : *pair)
            side.assign ((std::size_t) setup.maxBlockSize, 0.0f);

    warmUpLength = latency + (int) std::lround (0.06 * sampleRate);
    fadeLength = (int) std::lround (0.03 * sampleRate);
    splitter.hz.prepare (sampleRate, 0.03);
    splitter.amount.prepare (sampleRate, 0.03);
    highDelay.prepare (latency, setup.maxBlockSize);
    dryWet.prepare (sampleRate);
    bypassFade.prepare (sampleRate, setup.maxBlockSize, latency);
    reset();
}

void ModulationDevice::reset()
{
    slowClock = pulseClock = {};
    lastShape = (int) values[shape];
    seconds = 0;
    within = 0;
    changePosition = -1;
    start (slots[active], wantedConfiguration());

    splitter.hz.snap (values[lowCut]);
    splitter.share = 0;
    splitter.amount.snap (splitter.amount.targetValue());
    splitter.states = {};
    highDelay.reset();
    dryWet.reset();
    bypassFade.reset();
}

void ModulationDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    if (index == mix)               dryWet.setMixPercent (value);
    else if (index == output)       dryWet.setOutputDb (value);
    else if (index == bypass)       bypassFade.setBypassed (value >= 0.5f);
    else if (index == lowCut)
    {
        splitter.hz.setTarget (value);
        splitter.amount.setTarget (value > lowCutOff ? 1.0f : 0.0f);
    }
}

ModulationDevice::Slot::Configuration ModulationDevice::wantedConfiguration() const
{
    const auto wanted = (Type) (int) values[type];
    return { wanted, wanted == Type::phaser ? (int) std::lround (values[stages] * 0.5f) : 0 };
}

void ModulationDevice::start (Slot& slot, const Slot::Configuration& configuration)
{
    slot.configuration = configuration;
    slot.current().reset (values);
}

void ModulationDevice::updateClock (Clock& clock, Parameter free, Parameter synced, const Transport& transport)
{
    if (values[sync] < 0.5f)
    {
        clock.perSecond = values[free];
        return;
    }

    const double beats = LfoLength::beats ((int) values[synced]);
    clock.perSecond = sampleRate / (samplesPerBeat (transport.beatsPerMinute, sampleRate) * beats);

    if (transport.isPlaying && std::isfinite (transport.beatPosition))
    {
        const double place = transport.beatPosition / beats;
        if (std::abs (place - clock.cycles) > 1.0e-3) clock.hasJumped = true;
        clock.cycles = place;
    }
}

void ModulationDevice::splitLows (int numSamples)
{
    for (std::size_t i = 0; i < (std::size_t) numSamples; ++i)
    {
        if (splitter.hz.isMoving() || splitter.share == 0)
        {
            const double g = std::tan (pi * splitter.hz.next() / sampleRate);
            splitter.share = g / (1.0 + g);
        }

        const float amount = splitter.amount.next();

        for (std::size_t side = 0; side < 2; ++side)
        {
            double y = input[side][i];

            for (auto& state : splitter.states[side])
            {
                const double change = (y - state) * splitter.share, low = state + change;
                state = low + change;
                y -= low;
            }

            highs[side][i] = input[side][i] + amount * ((float) y - input[side][i]);
        }
    }
}

void ModulationDevice::render (Slot& slot, Pair& to, int start, int numSamples)
{
    const auto kind = slot.configuration.type;
    const bool takesAll = kind == Type::rotary;             // its drum is where the lows belong
    const auto& clock = usesPulse (kind) ? pulseClock : slowClock;
    const auto& ahead = takesAll ? input : highs;

    Chunk chunk;
    chunk.numSamples = numSamples;
    chunk.within = within;
    chunk.hasJumped = clock.hasJumped;
    chunk.cyclesPerSecond = clock.perSecond;

    const double later = Glides<1>::ticksAhead * tickLength / sampleRate;
    chunk.cycles = clock.cycles + later * clock.perSecond;
    chunk.seconds = seconds + later;

    for (std::size_t side = 0; side < 2; ++side)
    {
        chunk.ahead[side] = ahead[side].data() + start;
        chunk.dry[side] = (takesAll ? bypassFade.dry (side) : highDelay.delayed (side)) + start;
        chunk.output[side] = to[side].data() + start;
    }

    slot.current().process (chunk, values);

    if (! takesAll)
        for (std::size_t side = 0; side < 2; ++side)
            for (int n = 0; n < numSamples; ++n)
                chunk.output[side][n] += bypassFade.dry (side)[start + n] - chunk.dry[side][n];
}

void ModulationDevice::processChunk (int position, int numSamples)
{
    if (changePosition < 0 && wantedConfiguration() != slots[active].configuration)
    {
        start (slots[1 - active], wantedConfiguration());
        changePosition = 0;
    }

    render (slots[active], wet, position, numSamples);

    if (changePosition >= 0)
    {
        render (slots[1 - active], nextWet, position, numSamples);

        for (int n = 0; n < numSamples; ++n)
        {
            const float amount = std::clamp ((float) (++changePosition - warmUpLength) / (float) fadeLength, 0.0f, 1.0f);
            for (std::size_t side = 0; side < 2; ++side)
                wet[side][(std::size_t) (position + n)] += amount * (nextWet[side][(std::size_t) (position + n)] - wet[side][(std::size_t) (position + n)]);
        }

        if (changePosition >= warmUpLength + fadeLength)
        {
            active = 1 - active;
            changePosition = -1;
        }
    }
}

void ModulationDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    updateClock (slowClock, rate, division, block.transport);
    updateClock (pulseClock, pulseRate, pulseDivision, block.transport);

    if (std::exchange (lastShape, (int) values[shape]) != (int) values[shape])
        slowClock.hasJumped = pulseClock.hasJumped = true;

    for (int n = 0; n < block.numSamples; ++n)
    {
        input[0][(std::size_t) n] = isUsable (block.left[n]) ? block.left[n] : 0.0f;
        input[1][(std::size_t) n] = isUsable (block.right[n]) ? block.right[n] : 0.0f;
    }

    bypassFade.capture (input[0].data(), input[1].data(), block.numSamples);
    splitLows (block.numSamples);
    highDelay.push (highs[0].data(), highs[1].data(), block.numSamples);

    for (int start = 0; start < block.numSamples;)
    {
        const int count = std::min (block.numSamples - start, tickLength - within);
        processChunk (start, count);

        if (within == 0)
            slowClock.hasJumped = pulseClock.hasJumped = false;

        for (auto* clock : { &slowClock, &pulseClock })
            clock->cycles += clock->perSecond * count / sampleRate;

        seconds += count / sampleRate;
        within = (within + count) % tickLength;
        start += count;
    }

    for (int n = 0; n < block.numSamples; ++n)
    {
        const auto i = (std::size_t) n;
        dryWet.process (bypassFade.dry (0)[n], bypassFade.dry (1)[n], wet[0][i], wet[1][i]);
        block.left[n] = wet[0][i];
        block.right[n] = wet[1][i];
    }

    bypassFade.apply (block.left, block.right, block.numSamples);
    publish();
}

void ModulationDevice::publish()
{
    const auto shown = slots[active].configuration.type;
    const double cycles = (usesPulse (shown) ? pulseClock : slowClock).cycles;
    const auto angles = slots[active].rotary.angles();
    positions[0].store ((float) (shown == Type::rotary ? angles[0] : cycles - std::floor (cycles)), std::memory_order_relaxed);
    positions[1].store ((float) angles[1], std::memory_order_relaxed);
}

double ModulationDevice::tailSeconds() const
{
    const double back = std::abs (values[feedback]) * 0.01;
    if (back == 0) return 0.1;

    // The flanger's delay is up to five and a half times its middle.
    const double round = (Type) (int) values[type] == Type::flanger ? values[flangerDelay] * 0.0057 : 0.005;
    return 0.1 + round * std::log (0.001) / std::log (back);
}
}
