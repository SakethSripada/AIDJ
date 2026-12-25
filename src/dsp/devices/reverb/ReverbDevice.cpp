#include "dsp/devices/reverb/ReverbDevice.h"
#include "dsp/core/Denormals.h"
#include <limits>

namespace spritz::dsp
{
using namespace reverb;

namespace
{
constexpr double longestPredelaySeconds = 2.0;

/** The side level at 100% width. With unrelated channels a mono mix loses exactly 3 dB; this
    brings the loss down to 2.6 dB and is too little to hear as narrower. */
constexpr float normalSide = 0.9f;
}

std::unique_ptr<Processor> ReverbDevice::create()   { return std::make_unique<ReverbDevice>(); }

ReverbDevice::ReverbDevice()
{
    for (std::size_t i = 0; i < table.size(); ++i)
        setParameter (i, table[i].defaultValue);
}

template <typename Tail>
void ReverbDevice::Engine<Tail>::reset (bool needed)
{
    tail.forEachLine ([] (SincDelayLine& line) { line.reset(); });
    tail.restart();
    clearing.finish();
    isRunning = needed;
}

template <typename Tail>
void ReverbDevice::Engine<Tail>::beginGrid (bool needed, float coefficient)
{
    if (needed && ! isRunning)
    {
        if (! clearing.isDone())
            tail.forEachLine ([] (SincDelayLine& line) { line.reset(); });

        clearing.finish();
        tail.restart();
    }
    else if (! needed && isRunning)
    {
        clearing.start();
    }

    isRunning = needed;

    if (isRunning)
        tail.beginGrid (coefficient);
    else if (! clearing.isDone())
        clearing.step ([this] (auto&& clear) { tail.forEachLine (clear); });
}

void ReverbDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    glideCoefficient = (float) onePoleCoefficient (0.01, sampleRate / gridSize);

    for (auto& line : predelayLines)
        line.prepare ((int) (longestPredelaySeconds * sampleRate));

    predelayTime.prepare (sampleRate, 0.03);
    filter.prepare (sampleRate);
    early.prepare (sampleRate);
    room.tail.prepare (sampleRate);
    plate.tail.prepare (sampleRate);
    ducker.prepare (sampleRate);
    dryWet.prepare (sampleRate);
    bypassFade.prepare (sampleRate, setup.maxBlockSize, 0);
    plateShare.prepare (sampleRate, 0.1);

    for (auto* s : { &inputOpen, &earlyLevel, &tailLevel, &widthAmount })
        s->prepare (sampleRate, 0.02);

    reset();
}

void ReverbDevice::reset()
{
    applySettings();

    for (auto& line : predelayLines)
        line.reset();

    for (auto* s : { &inputOpen, &plateShare, &earlyLevel, &tailLevel, &widthAmount })
        s->snap (s->targetValue());

    filter.reset();
    early.reset();
    room.reset (mode() != Mode::plate);
    plate.reset (mode() == Mode::plate);
    ducker.reset();
    dryWet.reset();
    bypassFade.reset();
    gridPosition = 0;
    jumpToPredelay = true;
}

DecayTimes ReverbDevice::decayTimes() const
{
    return { values[decay], values[lowDecay], values[lowFrequency], values[highDecay], values[highFrequency] };
}

/** Everything that involves working out lengths or filters waits for the next grid period,
    so a burst of parameter changes costs no more than one. */
void ReverbDevice::applySettings()
{
    settingsChanged = false;
    const bool frozen = isOn (freeze);
    const double scale = values[size] * 0.01;
    const auto& space = spaceFor (mode());

    early.setSpace (mode(), scale);
    early.setDecay (decayTimes());
    plateShare.setTarget (mode() == Mode::plate ? 1.0f : 0.0f);

    // The tail that is fading out keeps its shape.
    if (mode() == Mode::plate)
        plate.tail.setSize (scale);
    else
        room.tail.setSpace (mode(), scale, values[decay]);

    // Movement needs reads between samples, which cost a little high end on each pass.
    // A frozen tail makes thousands of passes, so there only the lossless movement stays on.
    const double depth = frozen ? 0.0 : values[modulationDepth] * 0.01 * space.modulationSeconds * sampleRate;
    const float amount = values[diffusion] * 0.01f;
    room.tail.setDecay (decayTimes(), frozen);
    room.tail.setDiffusion (amount);
    room.tail.setModulation (values[modulationRate], depth, values[modulationDepth] * 0.01 * twoPi);
    plate.tail.setDecay (decayTimes(), frozen);
    plate.tail.setDiffusion (amount);
    plate.tail.setModulation (values[modulationRate], depth);

    // A longer tail holds more energy. Evening out half of that in decibels keeps long
    // reverbs from taking over without making short ones jump forward.
    tailLevel.setTarget ((float) (space.tailLevel * std::pow (values[decay] / 2.0, -0.25)));
    earlyLevel.setTarget ((float) (space.earlyLevel * values[reverb::early] * 0.01));
    inputOpen.setTarget (frozen ? 0.0f : 1.0f);
}

void ReverbDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    switch ((Parameter) index)
    {
        case lowCut:        filter.setLowCut (value, value > lowCutOff); break;
        case highCut:       filter.setHighCut (value, value < highCutOff); break;
        case width:         widthAmount.setTarget (value * 0.01f * normalSide); break;
        case duck:          ducker.setDepthDb (value); break;
        case duckRelease:   ducker.setReleaseMilliseconds (value); break;
        case mix:           dryWet.setMixPercent (value); break;
        case output:        dryWet.setOutputDb (value); break;
        case bypass:        bypassFade.setBypassed (value >= 0.5f); break;

        case predelay: case predelaySync: case predelayNote:
            break;

        default:
            settingsChanged = true;
            break;
    }
}

double ReverbDevice::predelaySamples (double beatsPerMinute) const
{
    double samples = isOn (predelaySync) ? noteLengthBeats ((int) values[predelayNote]) * samplesPerBeat (beatsPerMinute, sampleRate)
                                         : values[predelay] * 0.001 * sampleRate;

    while (samples > longestPredelaySeconds * sampleRate)
        samples *= 0.5;

    return std::round (samples);
}

void ReverbDevice::prepareInput (const float* left, const float* right, StereoGrid& dry, StereoGrid& wet, int count)
{
    for (std::size_t n = 0; n < (std::size_t) count; ++n)
    {
        dry.left[n] = left[n];
        dry.right[n] = right[n];
        predelayLines[0].push (dry.left[n]);
        predelayLines[1].push (dry.right[n]);

        // Predelays are always whole samples and never glide.
        const auto taps = predelayTime.next();
        const auto read = [&] (const SincDelayLine& line)
        {
            return taps.currentGain * line.read ((int) taps.current) + taps.nextGain * line.read ((int) taps.next);
        };

        float l = read (predelayLines[0]), r = read (predelayLines[1]);
        filter.process (l, r);
        const float open = inputOpen.next();
        wet.left[n] = l * open;
        wet.right[n] = r * open;
    }
}

void ReverbDevice::beginGrid()
{
    if (settingsChanged)
        applySettings();

    const bool isFading = plateShare.isMoving();
    early.beginGrid (glideCoefficient);
    room.beginGrid (isFading || mode() != Mode::plate, glideCoefficient);
    plate.beginGrid (isFading || mode() == Mode::plate, glideCoefficient);
}

void ReverbDevice::processGrid (float* left, float* right, GridSpan span)
{
    StereoGrid dry, wet, roomOut, plateOut, earlyOut {};
    prepareInput (left, right, dry, wet, span.count);
    early.process (wet.left.data(), wet.right.data(), earlyOut.left.data(), earlyOut.right.data(), span);

    const auto run = [&] (auto& engine, StereoGrid& out)
    {
        if (engine.isRunning)
            engine.tail.process (wet.left.data(), wet.right.data(), out.left.data(), out.right.data(), span);
        else
            out = {};
    };

    run (room, roomOut);
    run (plate, plateOut);

    for (std::size_t n = 0; n < (std::size_t) span.count; ++n)
    {
        const float share = plateShare.next(), level = tailLevel.next(), earlyGain = earlyLevel.next();
        const float l = earlyGain * earlyOut.left[n] + level * (roomOut.left[n] + share * (plateOut.left[n] - roomOut.left[n]));
        const float r = earlyGain * earlyOut.right[n] + level * (roomOut.right[n] + share * (plateOut.right[n] - roomOut.right[n]));

        const float gain = ducker.next (dry.left[n], dry.right[n]);
        const float mid = 0.5f * (l + r) * gain, side = 0.5f * (l - r) * widthAmount.next() * gain;
        left[n] = mid + side;
        right[n] = mid - side;
        dryWet.process (dry.left[n], dry.right[n], left[n], right[n]);
    }
}

void ReverbDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    lastTempo = block.transport.beatsPerMinute;

    if (jumpToPredelay)
        predelayTime.snap (predelaySamples (lastTempo));
    else
        predelayTime.setTarget (predelaySamples (lastTempo));

    jumpToPredelay = false;

    for (auto* channel : { block.left, block.right })
        for (int i = 0; i < block.numSamples; ++i)
            channel[i] = isUsable (channel[i]) ? channel[i] : 0.0f;

    bypassFade.capture (block.left, block.right, block.numSamples);

    for (int done = 0; done < block.numSamples;)
    {
        if (gridPosition == 0)
            beginGrid();

        const GridSpan span { gridPosition, std::min (gridSize - gridPosition, block.numSamples - done) };
        processGrid (block.left + done, block.right + done, span);
        gridPosition = (gridPosition + span.count) % gridSize;
        done += span.count;
    }

    bypassFade.apply (block.left, block.right, block.numSamples);
}

double ReverbDevice::tailSeconds() const
{
    if (isOn (freeze))
        return std::numeric_limits<double>::infinity();

    return predelaySamples (lastTempo) / sampleRate + values[decay] * std::max (1.0f, values[lowDecay]) * 1.2;
}
}
