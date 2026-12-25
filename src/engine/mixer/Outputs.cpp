#include "engine/mixer/Outputs.h"
#include <utility>

namespace spritz::engine::mix
{
namespace
{
// Two milliseconds of warning are enough for a gain that moves without a sound.
constexpr double lookaheadSeconds = 0.002;

// The limiter interpolates its peaks. On noise that is far too loud it can miss a tenth of a dB or two.
constexpr float marginDb = 0.25f;

void write (const StereoBlock& block, const std::array<float*, 2>& to, Ramp gain = unity)
{
    for (std::size_t c = 0; c < 2; ++c)
        if (to[c] != nullptr)
            for (int n = 0; n < quantum; ++n)
                to[c][n] = block.channels[c][(std::size_t) n] * at (gain, n);
}

void notePeaks (std::array<float, 2>& peaks, const StereoBlock& block)
{
    for (std::size_t c = 0; c < 2; ++c)
        peaks[c] = std::max (peaks[c], peakOf (block.channels[c]));
}
}

void SafetyLimiter::prepare (double sampleRate)
{
    limiter.prepare (sampleRate, lookaheadSeconds);
    ceiling.fill (dsp::dbToGain (ceilingDb - marginDb));
    link.fill (1);
    longestRelease = 4 * sampleRate;
    quiet.restart();
}

float SafetyLimiter::process (StereoBlock& block)
{
    if (! isUsable (block))
    {
        clear (block);
        limiter.reset();
    }

    quiet.saw (peakOf (block) > 0 ? 1.0f : 0.0f);
    if (quiet.isOver (longestRelease))
    {
        if (! std::exchange (isResting, true)) limiter.reset();
        clear (block);
        return 0;
    }

    isResting = false;

    return -dsp::gainToDb (limiter.process (block.channels[0].data(), block.channels[1].data(), quantum, ceiling.data(), link.data()));
}

void Outputs::prepare (double sampleRate)
{
    for (auto* l : { &master, &room, &cue }) l->prepare (sampleRate);
    loudness.prepare (sampleRate);
    roomHold = (int) (2 * sampleRate / quantum);
    reset();
}

void Outputs::reset()
{
    for (auto* l : { &master, &room, &cue }) l->reset();
    loudness.reset();
    masterPeak = cuePeak = {};
    reduction = 0;
    roomQuanta = 0;
}

void Outputs::process (Buses& buses, const std::array<Ramp, numMasterParams>& params, const Output& out)
{
    const auto get = [&] (MasterParam p) { return params[(std::size_t) p]; };
    const bool isDifferent = buses.voice != nullptr || ! isUnity (get (MasterParam::gain)), wasRunning = roomQuanta > 0;

    // The two limiters only agree again once they have forgotten the difference.
    roomQuanta = isDifferent ? roomHold : std::max (0, roomQuanta - 1);
    const bool needsRoom = roomQuanta > 0;
    StereoBlock roomSound;

    if (needsRoom)
    {
        // Its limiter has to know what went before.
        if (! wasRunning) room = master;
        roomSound = buses.music;
        room.process (roomSound);
    }

    applyGain (buses.music, get (MasterParam::gain));
    if (buses.voice != nullptr) add (buses.music, *buses.voice);
    reduction = std::max (reduction, master.process (buses.music));
    if (! needsRoom) roomSound = buses.music;

    cue.process (buses.cue);
    loudness.process (buses.music.channels[0].data(), buses.music.channels[1].data(), quantum);
    notePeaks (masterPeak, buses.music);

    write (buses.music, out.master);
    write (roomSound, out.booth, get (MasterParam::boothGain));
    writeHeadphones (buses.cue, roomSound, params, out);
}

void Outputs::writeHeadphones (const StereoBlock& decks, const StereoBlock& roomSound, const std::array<Ramp, numMasterParams>& params, const Output& out)
{
    const auto get = [&] (MasterParam p) { return params[(std::size_t) p]; };
    const Ramp gain = get (MasterParam::headphoneGain), mix = get (MasterParam::headphoneMix), split = get (MasterParam::headphoneSplit);
    StereoBlock phones;

    // Everything here is a mean of sounds below the ceiling, so it stays below it as well.
    for (std::size_t n = 0; n < (std::size_t) quantum; ++n)
    {
        const std::array<float, 2> a { decks.channels[0][n], decks.channels[1][n] }, b { roomSound.channels[0][n], roomSound.channels[1][n] };
        const std::array<float, 2> apart { 0.5f * (a[0] + a[1]), 0.5f * (b[0] + b[1]) };
        const float share = at (mix, (int) n), apartness = at (split, (int) n), level = at (gain, (int) n);

        for (std::size_t c = 0; c < 2; ++c)
        {
            const float together = a[c] + share * (b[c] - a[c]);
            phones.channels[c][n] = level * (together + apartness * (apart[c] - together));
        }
    }

    notePeaks (cuePeak, phones);
    write (phones, out.cue);
}
}
