#include "dsp/devices/timegate/TimeGateDevice.h"
#include "dsp/control/TempoSync.h"
#include "dsp/core/Denormals.h"

namespace spritz::dsp
{
using namespace timegate;

namespace
{
/** Song positions this close below a boundary count as being on it, since hosts round. */
constexpr double beatTolerance = 1.0e-7;

double cellOf (double beat, double size)    { return std::floor ((beat + beatTolerance) / size); }
}

std::unique_ptr<Processor> TimeGateDevice::create()     { return std::make_unique<TimeGateDevice>(); }

TimeGateDevice::TimeGateDevice()
{
    setPatterns (factoryPatterns());

    for (std::size_t i = 0; i < table.size(); ++i)
        setParameter (i, table[i].defaultValue);
}

void TimeGateDevice::setPatterns (PatternBank patterns)
{
    // Slots are never empty, so the audio thread needn't check.
    for (std::size_t i = 0; i < numSlots; ++i)
        if (patterns[i] == nullptr)
            patterns[i] = factoryPatterns()[i];

    bank = std::move (patterns);
    handoff.publish (std::make_shared<const PatternBank> (bank));
}

void TimeGateDevice::setPattern (std::size_t index, std::shared_ptr<const Pattern> pattern)
{
    auto changed = bank;
    changed.at (index) = std::move (pattern);
    setPatterns (std::move (changed));
}

void TimeGateDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    history.prepare (sampleRate);
    filter.prepare (sampleRate);
    dryWet.prepare (sampleRate);
    bypassFade.prepare (sampleRate, setup.maxBlockSize, 0);
    timeMix.prepare (sampleRate, 0.02);
    volumeMix.prepare (sampleRate, 0.02);
    handoff.update();
    playSlot (currentSlot);
    reset();
}

void TimeGateDevice::reset()
{
    history.clear();
    heads.reset();
    filter.reset();
    dryWet.reset();
    bypassFade.reset();
    timeMix.snap (timeMix.targetValue());
    volumeMix.snap (volumeMix.targetValue());
    heldNotes.fill (0);
    noteCounter = 0;
    lastGain = 1;
    correctionLeft = 0;
    wasPlaying = false;
}

void TimeGateDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    switch ((Parameter) index)
    {
        case Parameter::timeMix:    timeMix.setTarget (value * 0.01f); break;
        case Parameter::volumeMix:  volumeMix.setTarget (value * 0.01f); break;
        case lowCut:                filter.setLowCut (value, value > lowCutOff); break;
        case highCut:               filter.setHighCut (value, value < highCutOff); break;
        case mix:                   dryWet.setMixPercent (value); break;
        case output:                dryWet.setOutputDb (value); break;
        case bypass:                bypassFade.setBypassed (value >= 0.5f); break;

        case slot: case noteControl: case length: case speed: case quantize: case fade: case smooth: case numParameters:
            break;
    }
}

/** Once per block: anything that changes what the curves are or how they are read. */
void TimeGateDevice::pickUpSettings()
{
    const double newLength = lengthBeats[(int) values[length]], newSpeed = speeds[(int) values[speed]];

    if (handoff.update() || newLength != playing.length || newSpeed != playing.speed)
    {
        playing.length = newLength;
        playing.speed = newSpeed;
        playSlot (currentSlot);
    }

    // From 0.2 ms, too short to hear as anything but a hard edge, to 50 ms.
    correctionLength = std::max (1, (int) (sampleRate * 0.0002 * std::pow (250.0, values[smooth] * 0.01)));
}

void TimeGateDevice::playSlot (int index)
{
    currentSlot = index;
    playing.pattern = (*handoff.latest())[(std::size_t) index].get();
    ++playing.version;
}

void TimeGateDevice::handleNote (const NoteEvent& event)
{
    if (event.type == NoteEvent::Type::allOff)
    {
        heldNotes.fill (0);
        return;
    }

    const int note = (int) std::lround (event.pitch) - firstSlotNote;

    if (note < 0 || note >= (int) numSlots)
        return;

    if (event.type == NoteEvent::Type::on)
        heldNotes[(std::size_t) note] = ++noteCounter;
    else if (event.type == NoteEvent::Type::off)
        heldNotes[(std::size_t) note] = 0;
}

/** The note pressed last wins; with none held, the parameter decides. */
int TimeGateDevice::requestedSlot() const
{
    const auto latest = std::max_element (heldNotes.begin(), heldNotes.end());
    return values[noteControl] >= 0.5f && *latest > 0 ? (int) (latest - heldNotes.begin())
                                                      : std::clamp ((int) std::lround (values[slot]) - 1, 0, (int) numSlots - 1);
}

void TimeGateDevice::choosePattern (double beat, bool atOnce)
{
    const int wanted = requestedSlot();

    if (wanted == currentSlot)
        return;

    const int choice = (int) values[quantize];
    const double step = choice == quantizeToPattern ? playing.length : quantizeBeats[choice];

    if (atOnce || step == 0.0 || cellOf (beat, step) != cellOf (previousBeat, step))
        playSlot (wanted);
}

TimeGateDevice::Position TimeGateDevice::positionAt (double beat) const
{
    const double window = cellOf (beat, playing.length);
    return { beat, window, std::clamp (beat / playing.length - window, 0.0, 1.0) };
}

ReadHeads::Target TimeGateDevice::targetAt (const Position& position, double beatsPerSample) const
{
    // Playing at a fraction of the speed falls behind steadily, and stretches the curve too:
    // a pattern that plays backward does so at the reduced speed.
    const auto behind = [&] (double phase, double curve) { return phase * (1.0 - playing.speed) + playing.speed * curve; };
    const auto& curve = playing.pattern->time;
    const auto here = curve.at (position.phase);
    const double offset = behind (position.phase, here.value);

    ReadHeads::Target target;
    target.source = { position.window, here.piece, playing.version };

    // The slope says how fast the sound is being read. Look back instead of ahead just before
    // a jump, where the curve ahead belongs to something else.
    const double step = beatsPerSample / playing.length;
    const double direction = curve.nextJump (position.phase) - position.phase > 1.5 * step ? 1.0 : -1.0;
    const double nearby = position.phase + direction * step;
    target.speed = 1.0 - direction * (behind (nearby, curve.at (nearby).value) - offset) / step;

    const double offsetSamples = offset * playing.length / beatsPerSample;

    target.beat = position.beat - offset * playing.length;
    target.nextBeat = target.beat + target.speed * beatsPerSample;
    target.place.runStart = history.currentRunStart();

    if (offsetSamples < 1.0e-3)
        return target;

    // Reading backward toward the start of what is known has to fade to the live sound
    // before it gets there.
    const double runOut = target.speed < 0.0 ? 32.0 - target.speed * values[fade] * 0.001 * sampleRate : 0.0;

    if (const auto place = history.find (target.beat, std::max (32.0, runOut), runOut, heads.recordingFor (target.beat)))
    {
        target.place = *place;
        target.isLive = false;
    }

    return target;
}

int TimeGateDevice::fadeSamplesFrom (const Position& position, double beatsPerSample) const
{
    // A fade has to be over by the next jump.
    const double untilJump = (playing.pattern->time.nextJump (position.phase) - position.phase) * playing.length / beatsPerSample;
    return std::max (4, (int) std::min (values[fade] * 0.001 * sampleRate, untilJump));
}

/** The volume for one sample. `position` is null while the song is stopped. */
float TimeGateDevice::nextGain (const Position* position, bool settle)
{
    float target = 1.0f;
    ReadHeads::Target::Source source {};
    const float depth = volumeMix.next();

    if (position != nullptr)
    {
        const auto volume = playing.pattern->volume.at (position->phase);
        target += depth * ((float) volume.value - 1.0f);
        source = { position->window, volume.piece, playing.version };
    }

    if (source != gainSource)
    {
        gainSource = source;
        gainCorrection = lastGain - target;
        correctionLeft = correctionLength;
    }

    if (settle)
        correctionLeft = 0;

    lastGain = target;

    if (correctionLeft > 0)
    {
        const float t = (float) correctionLeft / (float) correctionLength;
        lastGain += gainCorrection * t * t * (3.0f - 2.0f * t);
        --correctionLeft;
    }

    return lastGain;
}

void TimeGateDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;
    pickUpSettings();

    if (block.numSamples == 0)
        return;

    for (auto* channel : { block.left, block.right })
        for (int i = 0; i < block.numSamples; ++i)
            channel[i] = isUsable (channel[i]) ? channel[i] : 0.0f;

    bypassFade.capture (block.left, block.right, block.numSamples);

    const bool isPlaying = block.transport.isPlaying;
    const double beatsPerSample = 1.0 / samplesPerBeat (block.transport.beatsPerMinute, sampleRate);
    lastTempo = block.transport.beatsPerMinute;
    bool hasJumped = false;

    if (isPlaying)
        hasJumped = history.moveTo (block.transport.beatPosition, beatsPerSample, block.numSamples);
    else if (wasPlaying)
        history.forgetSong();

    const bool hasStarted = isPlaying && ! wasPlaying;

    if (hasStarted)
    {
        timeMix.snap (timeMix.targetValue());
        volumeMix.snap (volumeMix.targetValue());
    }

    auto event = block.events.begin();

    for (int i = 0; i < block.numSamples; ++i)
    {
        const float dryLeft = block.left[i];
        const float dryRight = block.right[i];
        history.push (dryLeft, dryRight);

        for (; event != block.events.end() && event->sampleOffset <= i; ++event)
            handleNote (*event);

        SongHistory::Frame wet;
        float gain;

        if (isPlaying)
        {
            const double beat = history.beat();
            choosePattern (beat, hasJumped && i == 0);
            previousBeat = beat;

            const auto position = positionAt (beat);
            const auto target = targetAt (position, beatsPerSample);

            // At the start of the song, or of a loop that starts a window, the first sound is
            // read from the first sample there is, and must arrive with its attack intact.
            const bool atOnce = hasJumped && i == 0 && (target.isLive || target.place.index - (double) target.place.runStart < 1.0);
            wet = heads.next (history, target, atOnce ? ReadHeads::Entry::atOnce : ReadHeads::Entry::fadeIn, fadeSamplesFrom (position, beatsPerSample));
            gain = nextGain (&position, hasStarted && i == 0);
        }
        else
        {
            wet = heads.next (history, {}, ReadHeads::Entry::fadeIn, std::max (4, (int) (values[fade] * 0.001 * sampleRate)));
            gain = nextGain (nullptr, false);
        }

        const float amount = timeMix.next();
        float left = gain * (dryLeft + amount * (wet.left - dryLeft));
        float right = gain * (dryRight + amount * (wet.right - dryRight));
        filter.process (left, right);
        dryWet.process (dryLeft, dryRight, left, right);
        block.left[i] = left;
        block.right[i] = right;
    }

    bypassFade.apply (block.left, block.right, block.numSamples);
    wasPlaying = isPlaying;
}

double TimeGateDevice::tailSeconds() const
{
    // Patterns reach back at most two of their own lengths in practice.
    return 2.0 * lengthBeats[(int) values[length]] * samplesPerBeat (lastTempo, sampleRate) / sampleRate;
}
}
