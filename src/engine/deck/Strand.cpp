#include "engine/deck/Strand.h"
#include <algorithm>
#include <cmath>

namespace spritz::engine
{
namespace
{
constexpr double voiceFadeSeconds = 0.010, unsteadyFadeSeconds = 0.003, starvedFadeSeconds = 0.003;
constexpr int starvedLookAhead = 256;                   // frames; longer than its fade

/** Outside of these rates a stretcher has too little or too much to work with. */
constexpr double slowestStretch = 0.1, fastestStretch = 1.9;
}

void Strand::reset (const DeckTools&, Sound sound)
{
    stretch.stop();
    playing = std::move (sound);
    vinyl = {};
    gain.set (false);
    keyLocked.set (false);
    resident.set (true);
    hasBegun = startsWhenReady = isReady = false;
    predecessor = nullptr;
    ++life;
}

void Strand::startPlanned (const DeckTools& tools, Sound sound, PlannedCourse where, double heardFrom, double framesUntilHeard, bool needsStretch)
{
    reset (tools, std::move (sound));
    planned = std::move (where);
    heardAt = heardFrom;
    course = &planned;
    isPlanned = true;

    if (needsStretch)
        stretch.start (playing.asset->stems() * 2, tools.clock, tools.clock + (Frame) std::max (0.0, framesUntilHeard));
}

void Strand::startLive (const DeckTools& tools, Sound sound, const Motion& motion, bool needsStretch)
{
    reset (tools, std::move (sound));
    planned = {};
    course = &motion;
    isPlanned = false;

    if (needsStretch)
        stretch.start (playing.asset->stems() * 2, tools.clock, tools.clock);
}

void Strand::startInPlaceOf (Strand& before, const DeckTools& tools, Sound sound, float fadeFrames, bool needsStretch)
{
    reset (tools, std::move (sound));
    playing.gridKeeper = before.playing.gridKeeper;
    planned = before.planned;
    isPlanned = before.isPlanned;
    own = before.own;
    course = before.course == &before.planned ? static_cast<const Course*> (&planned) : before.course == &before.own ? &own : before.course;

    if (needsStretch)
        stretch.start (playing.asset->stems() * 2, tools.clock, tools.clock);

    beginWhenReady (&before, fadeFrames);
}

void Strand::begin (float fadeFrames, int wait, Fade::Shape shape)
{
    hasBegun = true;
    startsWhenReady = false;
    gain.start (true, fadeFrames, wait, shape);
}

void Strand::beginWhenReady (Strand* before, float fadeFrames)
{
    startsWhenReady = true;
    predecessor = before;
    predecessorLife = before != nullptr ? before->life : 0;
    handoverFrames = fadeFrames;
}

void Strand::takeOverIfReady()
{
    if (! startsWhenReady || hasBegun || ! isReady) return;

    // Two turntables at one place make the same sound. Two stretchers don't quite.
    const auto shape = stretch.isRunning() ? Fade::Shape::equalPower : Fade::Shape::equalGain;
    if (predecessor != nullptr && predecessor->life == predecessorLife) predecessor->leave (handoverFrames, 0, shape);
    begin (handoverFrames, 0, shape);
}

void Strand::leave (float fadeFrames, int wait, Fade::Shape shape)
{
    if (! hasBegun) { drop(); return; }
    gain.start (false, fadeFrames, wait, shape);
}

void Strand::drop()
{
    stretch.stop();
    playing = {};
    planned = {};
    course = nullptr;
    hasBegun = false;
    ++life;
}

void Strand::detach (const Motion& asBefore)
{
    own = asBefore;
    course = &own;
}

bool Strand::hasRead (double tape) const
{
    const double read = stretch.isRunning() ? (double) stretch.readUpTo() : course->tapeAt (quantum) + VinylVoice::longestRead() / 2;
    return read > tape;
}

bool Strand::wantsStretch (const PitchSetting& pitch, double rate) const
{
    if (rate < slowestStretch || rate > fastestStretch) return false;
    if (! isPlanned && static_cast<const Motion*> (course)->isUnsteady()) return false;
    return pitch.keyLock || std::abs (pitch.semitones) > 0.005f;
}

void Strand::renderVoices (DeckTools& tools, const PitchSetting& pitch, const ChannelPointers& out) noexcept
{
    const auto& asset = *playing.asset;
    const double rate = (course->tapeAt (quantum) - course->tapeAt (0)) / quantum;
    const bool wants = wantsStretch (pitch, rate);

    if (wants && ! stretch.isRunning())
        stretch.start (asset.stems() * 2, tools.clock, tools.clock);

    const float semitones = pitch.semitones + (pitch.keyLock || rate <= 0 ? 0.0f : 12.0f * (float) std::log2 (rate));

    if (stretch.isRunning())
        stretch.render (*course, asset, tools.reader, tools.work, tools.clock, semitones, tools.spareGrains);

    if (! hasBegun)
    {
        isReady = ! wants || stretch.isReady() || ! stretch.isRunning();
        return;
    }

    const bool canStretch = wants && stretch.isReady();

    if (canStretch && gain.level() == 0 && ! gain.isLeaving())
        keyLocked.set (true);
    else if (canStretch == keyLocked.isLeaving())
        keyLocked.start (canStretch, (float) ((canStretch ? voiceFadeSeconds : unsteadyFadeSeconds) * tools.sampleRate), 0, Fade::Shape::equalGain);

    if (keyLocked.isOff() && ! wants) stretch.stop();

    const bool usesStretch = ! keyLocked.isOff() && stretch.isReady();
    if (! usesStretch || ! keyLocked.isOn()) vinyl.render (*course, asset, tools.reader, tools.work, out);
    if (usesStretch) mixVoices (out, asset.stems() * 2);
}

/** Both voices play the same place, so they are partly alike: the more so, the closer the rate is to
    normal. The fade makes up for what they add up to. */
void Strand::mixVoices (const ChannelPointers& out, int channels) noexcept
{
    if (keyLocked.isOn())
    {
        for (std::size_t c = 0; c < (std::size_t) channels; ++c)
            std::copy_n (stretch.output()[c], quantum, out[c]);
        return;
    }

    if (keyLocked.level() == 0 || keyLocked.level() == 1)
    {
        double both = 0, a = 0, b = 0;

        for (std::size_t c = 0; c < (std::size_t) channels; ++c)
            for (std::size_t i = 0; i < (std::size_t) quantum; ++i)
            {
                const double x = out[c][i], y = stretch.output()[c][i];
                both += x * y;
                a += x * x;
                b += y * y;
            }

        voiceLikeness = a > 0 && b > 0 ? (float) std::clamp (both / std::sqrt (a * b), 0.0, 1.0) : 1.0f;
    }

    Fade::Gains locked;
    keyLocked.fill (locked);

    for (std::size_t c = 0; c < (std::size_t) channels; ++c)
        for (std::size_t i = 0; i < (std::size_t) quantum; ++i)
        {
            const float in = locked[i], away = 1 - in;
            const float level = 1.0f / std::sqrt (in * in + away * away + 2 * voiceLikeness * in * away);
            out[c][i] = level * (in * stretch.output()[c][i] + away * out[c][i]);
        }
}

void Strand::render (DeckTools& tools, const PitchSetting& pitch, DeckSound& deck) noexcept
{
    alignas (32) std::array<float, (std::size_t) (maxChannels * quantum)> buffer;
    ChannelPointers out;
    for (std::size_t c = 0; c < out.size(); ++c) out[c] = buffer.data() + c * (std::size_t) quantum;

    renderVoices (tools, pitch, out);
    if (! hasBegun) return;

    // A part that isn't in memory is met with the sound already faded out.
    const auto& asset = *playing.asset;
    const auto soon = (Frame) std::llround (course->tapeAt (quantum + starvedLookAhead));
    const bool isThere = tools.reader.isResident (*course, asset, soon)
                      && tools.reader.isResident (*course, asset, (Frame) std::llround (course->tapeAt (0)) - 32);

    if (isThere == resident.isLeaving())
        resident.start (isThere, (float) (starvedFadeSeconds * tools.sampleRate));

    Fade::Gains gains, residency;
    gain.fill (gains);
    resident.fill (residency);

    deck.isSilent = false;

    for (int stem = 0; stem < asset.stems(); ++stem)
    {
        for (int side = 0; side < 2; ++side)
        {
            const float* const from = out[(std::size_t) (stem * 2 + side)];
            auto& to = deck.stems[(std::size_t) stem].channels[(std::size_t) side];
            for (std::size_t i = 0; i < (std::size_t) quantum; ++i)
                to[i] += gains[i] * residency[i] * from[i];
        }
    }

    if (asset.stems() > 1) deck.hasStems = true;
    if (gain.isOff()) drop();
}
}
