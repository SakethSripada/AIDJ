#include "dsp/devices/timegate/ReadHeads.h"
#include "dsp/core/Math.h"

namespace spritz::dsp::timegate
{
void ReadHeads::reset()
{
    current = {};
    leaving.fill ({});
}

bool ReadHeads::continuesAt (double beat) const
{
    return std::abs (beat - current.target.nextBeat) < 1.0e-4;
}

SongHistory::Current ReadHeads::recordingFor (double beat) const
{
    if (! continuesAt (beat))
        return {};

    return { current.target.place.runStart, current.position >= current.length };
}

/** Eases in and out, because a sudden start to a fade is a faint click of its own. */
float ReadHeads::progress (const Head& h)
{
    const float t = (float) h.position / (float) h.length;
    return t * t * (3.0f - 2.0f * t);
}

float ReadHeads::rising (const Head& h)
{
    if (h.position >= h.length)
        return 1.0f;

    const float t = progress (h);
    return h.equalPower ? std::sin (t * (float) (pi * 0.5)) : t;
}

float ReadHeads::falling (const Head& h)
{
    const float t = progress (h);
    return h.gain * (h.equalPower ? std::cos (t * (float) (pi * 0.5)) : 1.0f - t);
}

SongHistory::Frame ReadHeads::read (const SongHistory& history, const Target& target)
{
    return target.isLive ? history.newestFrame() : history.read (target.place, target.speed);
}

void ReadHeads::release (Head head, int fadeSamples, bool equalPower)
{
    head.gain = rising (head);
    head.position = 0;
    head.length = fadeSamples;
    head.equalPower = equalPower;

    // With every place taken, the quietest is the least missed.
    auto* quietest = &leaving[0];

    for (auto& h : leaving)
        if (h.length == 0 || (quietest->length != 0 && falling (h) < falling (*quietest)))
            quietest = &h;

    *quietest = head;
}

void ReadHeads::advance (Head& head, const SongHistory& history) const
{
    auto& target = head.target;
    const double wanted = head.distance ? current.target.place.index + *head.distance : target.place.index + target.speed;
    target.place.index = std::clamp (wanted, (double) target.place.runStart, (double) history.newest());

    if (head.distance)
        target.speed = current.target.speed;
}

SongHistory::Frame ReadHeads::next (const SongHistory& history, const Target& target, Entry entry, int fadeSamples)
{
    const auto indexOf = [&] (const Target& t) { return t.isLive ? (double) history.newest() : t.place.index; };
    const auto& before = current.target;
    const double expected = before.isLive ? (double) history.newest() : before.place.index + before.speed;
    const bool sameStretch = before.isLive == target.isLive && before.source == target.source && before.place.runStart == target.place.runStart;

    if (! sameStretch && std::abs (indexOf (target) - expected) > 0.5)
    {
        // Two unrelated sounds need constant power. The same sound twice, as when a second
        // recording of the same beats takes over, needs gains that add up to one. So does the
        // live sound against itself a moment later.
        const bool isSameBeat = continuesAt (target.beat);
        const bool equalPower = ! before.isLive && ! target.isLive && ! isSameBeat;
        for (auto& h : leaving)
            h.distance.reset();

        Head old = current;
        old.target.place.index = std::min (expected, (double) history.newest());

        if (isSameBeat && ! before.isLive && ! target.isLive)
            old.distance = old.target.place.index - target.place.index;

        release (old, fadeSamples, equalPower);

        current.position = 0;
        current.length = entry == Entry::atOnce ? 0 : fadeSamples;
        current.equalPower = equalPower;
    }

    current.target = target;
    auto out = read (history, target);
    const float gain = rising (current);

    if (gain != 1.0f)
        out = { out.left * gain, out.right * gain };

    if (current.position < current.length)
        ++current.position;

    for (auto& h : leaving)
    {
        if (h.length == 0)
            continue;

        if (h.position > 0)
            advance (h, history);

        const auto x = read (history, h.target);
        const float level = falling (h);
        out.left += level * x.left;
        out.right += level * x.right;
        if (++h.position >= h.length)
            h.length = 0;
    }

    return out;
}
}
