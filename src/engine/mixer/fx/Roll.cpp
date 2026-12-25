#include "engine/mixer/fx/Roll.h"
#include "dsp/core/Math.h"
#include <bit>
#include <utility>

namespace spritz::engine::mix
{
namespace
{
constexpr double secondsRemembered = 5.0;       // four beats at 50 BPM
constexpr int longestFade = 128;

int fadeFor (double sliceFrames)                { return std::min (longestFade, (int) (sliceFrames * 0.25)); }
}

Roll::Roll (double sampleRate) : capacity ((Place) std::bit_ceil ((std::uint64_t) (secondsRemembered * sampleRate)))
{
    for (auto& channel : memory)
        channel.assign ((std::size_t) capacity, 0.0f);
}

void Roll::remember (const StereoBlock& block, Frame frame)
{
    if (std::exchange (expected, frame + quantum) != frame)
        firstValid = written;

    // The capacity is a multiple of the quantum, so a block never wraps.
    const auto start = (std::size_t) (written & (capacity - 1));

    for (std::size_t c = 0; c < 2; ++c)
        std::copy (block.channels[c].begin(), block.channels[c].end(), memory[c].begin() + (std::ptrdiff_t) start);

    written += quantum;
}

void Roll::listen (const StereoBlock& block, const MixerTime& time)
{
    remember (block, time.frame);
}

double Roll::usableSize (double wanted, double beatsPerFrame) const
{
    while (wanted / beatsPerFrame > (double) (capacity - 4 * quantum - longestFade))
        wanted *= 0.5;

    return wanted;
}

/** The quantum that is starting has been stored already. */
void Roll::begin (const MixerTime& time, double newSize)
{
    // A roll that is a little early means the beat to come.
    constexpr double early = 1.0 / 16;

    size = newSize;
    anchorBeat = std::floor ((time.beat + quantum * time.beatsPerFrame) / size + early) * size;

    const Place now = written - quantum;
    const auto placeOf = [&] (double beat) { return now + (Place) std::llround ((beat - time.beat) / time.beatsPerFrame); };

    while (placeOf (anchorBeat) < std::max (firstValid, written - capacity + longestFade))
        anchorBeat += size;

    sliceStart = placeOf (anchorBeat);
    current = { now, 1 };
    fadePosition = fadeFrames = 0;
    isRolling = true;
}

void Roll::resize (const MixerTime& time, double newSize)
{
    // The slice begins on a multiple of its size. A longer one may have to begin earlier.
    const double anchor = std::floor (anchorBeat / newSize + 1.0e-6) * newSize;
    const Place start = sliceStart - (Place) std::llround ((anchorBeat - anchor) / time.beatsPerFrame);

    if (start - longestFade > std::max (firstValid, written - capacity))
    {
        anchorBeat = anchor;
        sliceStart = start;
    }

    size = newSize;

    const double frames = size / time.beatsPerFrame, sinceAnchor = (time.beat - anchorBeat) / time.beatsPerFrame;

    if (sinceAnchor <= 0)
        return;

    const double wanted = sinceAnchor - std::floor (sinceAnchor / frames) * frames;
    const double off = (double) (current.place - sliceStart) - wanted;

    // Already in the right place, or about to be?
    if (std::abs (off - std::round (off / frames) * frames) > 2.0 || (double) (current.place - sliceStart) > frames)
        switchTo ({ sliceStart + (Place) std::llround (wanted), current.gain }, fadeFor (frames));
}

void Roll::switchTo (Voice next, int fadeOver)
{
    last = current;
    current = next;
    fadePosition = 0;
    fadeFrames = std::max (1, fadeOver);
}

float Roll::heard (std::size_t channel, const Voice& v, float openFrames) const
{
    if (! isRemembered (v.place))
        return 0;

    const float left = openFrames - (float) (v.place - sliceStart);
    const float gate = std::clamp (left * (1.0f / longestFade), 0.0f, 1.0f);
    return v.gain * gate * memory[channel][(std::size_t) (v.place & (capacity - 1))];
}

void Roll::process (StereoBlock& block, const FxInput& in)
{
    const auto& time = in.time;
    const double wantedSize = usableSize (in.setting (sizeBeats), time.beatsPerFrame);

    // Once the slice is safe, storing more would overwrite it in the end.
    if (! isRolling || written + quantum < sliceStart - longestFade + capacity)
        remember (block, time.frame);

    if (! isRolling)
        begin (time, wantedSize);
    else if (wantedSize != size)
        resize (time, wantedSize);

    const double frames = size / time.beatsPerFrame;

    // When the voice that is heard has played its slice to the end, in frames from here.
    const double beatOfSlice = time.beat + (double) (sliceStart - current.place) * time.beatsPerFrame;
    const double round = std::round ((beatOfSlice - anchorBeat) / size) + 1;
    const auto seam = (std::int64_t) std::llround ((anchorBeat + round * size - time.beat) / time.beatsPerFrame);

    const float openPart = in.setting (length);
    const float openFrames = openPart >= 1.0f ? 1.0e9f : std::max (0.02f, openPart) * (float) frames;

    for (int n = 0; n < quantum; ++n)
    {
        if (n == std::max<std::int64_t> (0, seam - fadeFor (frames)) && seam >= n)
            switchTo ({ sliceStart - (seam - n), current.gain * (1.0f - in.setting (decay)) }, (int) (seam - n));


        const bool isFading = fadePosition < fadeFrames;
        const float turn = isFading ? (float) (dsp::pi * 0.5) * (float) (++fadePosition) / (float) fadeFrames : 0.0f;
        const float fadeIn = isFading ? std::sin (turn) : 1.0f, fadeOut = isFading ? std::cos (turn) : 0.0f;

        for (std::size_t c = 0; c < 2; ++c)
        {
            const float y = fadeIn * heard (c, current, openFrames) + (isFading ? fadeOut * heard (c, last, openFrames) : 0.0f);
            auto& x = block.channels[c][(std::size_t) n];
            x += at (in.amount, n) * (y - x);
        }

        ++current.place;
        ++last.place;
    }
}
}
