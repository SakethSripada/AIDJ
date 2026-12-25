#include "SampleReader.h"
#include "dsp/core/Math.h"
#include "dsp/core/Simd.h"

namespace spritz::dsp
{
namespace
{
/** How alike two stretches of audio are, from the two sides of a crossfade. Alike material
    needs gains that add up to one, unrelated material needs powers that do. Looks at 256
    evenly spread frames, which bounds the cost on the audio thread. */
float similarity (const SampleBuffer& buffer, const SampleRegion& region)
{
    const int count = (int) std::min<std::int64_t> (region.crossfade, 256);
    double cross = 0, first = 0, second = 0;

    for (int i = 0; i < count; ++i)
    {
        const auto position = region.loopEnd - region.crossfade + region.crossfade * i / count;
        const auto a = (std::int64_t) region.toSource ((double) position);
        const auto b = (std::int64_t) region.toSource ((double) (position - region.loopLength()));

        for (int c = 0; c < (buffer.isStereo() ? 2 : 1); ++c)
        {
            const double x = buffer.channel (c)[a], y = buffer.channel (c)[b];
            cross += x * y;
            first += x * x;
            second += y * y;
        }
    }

    const double energy = std::sqrt (first * second);
    return energy > 1.0e-12 ? (float) std::clamp (cross / energy, -0.5, 1.0) : 1.0f;
}

template <int numChannels>
StereoFrame convolve (const SincTable::Kernel& kernel, const float* left, const float* right)
{
    const float blends[] { kernel.blend, kernel.blend, kernel.blend, kernel.blend }, zeros[4] {};
    const auto blend = Float4::load (blends);
    auto sumLeft = Float4::load (zeros), sumRight = sumLeft;

    for (int tap = 0; tap < kernel.numTaps; tap += 4)
    {
        const auto here = Float4::load (kernel.here + tap);
        const auto weights = here + (Float4::load (kernel.next + tap) - here) * blend;
        sumLeft = sumLeft + weights * Float4::load (left + tap);

        if constexpr (numChannels == 2)
            sumRight = sumRight + weights * Float4::load (right + tap);
    }

    const auto total = [] (Float4 x)
    {
        float lanes[4];
        x.store (lanes);
        return (lanes[0] + lanes[1]) + (lanes[2] + lanes[3]);
    };

    return { total (sumLeft), total (sumRight) };
}

std::int64_t positiveModulo (std::int64_t a, std::int64_t b)
{
    const auto r = a % b;
    return r < 0 ? r + b : r;
}
}

SampleRegion SampleRegion::make (const SampleBuffer& buffer, Loop loop, bool reverse, double begin, double end,
                                 double loopStart, double loopEnd, double crossfadeFrames)
{
    SampleRegion r;
    r.numFrames = buffer.numFrames();
    r.reverse = reverse;

    if (r.numFrames == 0)
        return r;

    const auto toFrame = [&] (double fraction)
    {
        return std::clamp<std::int64_t> (std::llround (fraction * (double) r.numFrames), 0, r.numFrames);
    };

    r.begin = std::min (toFrame (std::min (begin, end)), r.numFrames - 1);
    r.end = std::max (toFrame (std::max (begin, end)), r.begin + 1);
    r.loopStart = std::clamp (toFrame (std::min (loopStart, loopEnd)), r.begin, r.end);
    r.loopEnd = std::clamp (toFrame (std::max (loopStart, loopEnd)), r.begin, r.end);

    if (reverse)
    {
        const auto flip = [&] (std::int64_t& a, std::int64_t& b)
        {
            const auto oldA = a;
            a = r.numFrames - b;
            b = r.numFrames - oldA;
        };

        flip (r.begin, r.end);
        flip (r.loopStart, r.loopEnd);
    }

    constexpr std::int64_t shortestLoop = 16;

    if (loop == Loop::off || r.loopLength() < shortestLoop)
        return r;

    r.loop = loop;

    if (loop == Loop::forward)
    {
        r.crossfade = std::clamp<std::int64_t> (std::llround (crossfadeFrames), 0, r.loopLength() / 2);

        // The fade brings in what comes before the loop. Without enough of it, the loop starts later.
        if (r.crossfade > 0)
        {
            r.loopStart = std::max (r.loopStart, std::min (r.crossfade, r.loopEnd));
            r.crossfade = std::min (r.crossfade, r.loopLength());
            r.similarity = dsp::similarity (buffer, r);
        }
    }

    return r;
}

SampleReader::Speed SampleReader::Speed::from (double framesPerSample)
{
    Speed speed;

    if (framesPerSample <= 1.0)
        return speed;

    const double octaves = std::log2 (framesPerSample);
    speed.octave = std::min ((int) octaves, SampleBuffer::numOctaves - 1);
    speed.step = std::min ((int) std::lround ((octaves - speed.octave) * SincTable::stepsPerOctave), SincTable::stepsPerOctave);
    speed.scale = 1.0 / (double) (1 << speed.octave);
    speed.stretch = std::exp2 (speed.octave + (double) speed.step / SincTable::stepsPerOctave);
    return speed;
}

StereoFrame SampleReader::readSource (double sourceFrame, const Speed& speed) const
{
    const double position = std::clamp (sourceFrame * speed.scale, 0.0, (double) buffer->numFrames (speed.octave));
    const auto whole = (std::int64_t) position;
    const auto kernel = table->kernel (speed.step, position - (double) whole);
    const auto first = whole - (kernel.numTaps / 2 - 1);
    const float* left = buffer->channel (0, speed.octave) + first;

    if (! buffer->isStereo())
    {
        const float sum = convolve<1> (kernel, left, left).left;
        return { sum, sum };
    }

    return convolve<2> (kernel, left, buffer->channel (1, speed.octave) + first);
}

StereoFrame SampleReader::read (const SampleRegion& region, double position, bool hasLooped, const Speed& speed) const
{
    if (region.loop == SampleRegion::Loop::off)
        return readSource (region.toSource (position), speed);

    if (region.crossfade > 0)
        return position < (double) (region.loopEnd - region.crossfade) ? readSource (region.toSource (position), speed)
                                                                       : readCrossfade (region, position, speed);

    const double reach = SincTable::baseTaps / 2 * speed.stretch + 2.0;
    const auto isNear = [&] (std::int64_t join) { return std::abs (position - (double) join) < reach; };
    const bool nearJoin = isNear (region.loopEnd) || isNear (region.wrapPoint()) || (hasLooped && isNear (region.loopStart));
    return nearJoin ? readAcrossJoin (region, position, hasLooped, speed)
                    : readSource (region.toSource (position), speed);
}

/** The octave copies don't know about the loop, so across a join the original frames are
    collected in playing order and filtered here. Costs more with speed, but only near joins. */
StereoFrame SampleReader::readAcrossJoin (const SampleRegion& region, double position, bool hasLooped, const Speed& speed) const
{
    const double reach = SincTable::baseTaps / 2 * speed.stretch, perFrame = 1.0 / speed.stretch;
    const auto first = (std::int64_t) std::ceil (position - reach), last = (std::int64_t) std::floor (position + reach);
    const float* left = buffer->channel (0);
    const float* right = buffer->channel (1);
    const auto period = region.period();
    float sumLeft = 0, sumRight = 0, sumWeights = 0;

    for (auto i = first; i <= last; ++i)
    {
        auto frame = i;

        if (i >= region.wrapPoint() || (i < region.loopStart && hasLooped))
            frame = region.loopStart + positiveModulo (i - region.loopStart, period);

        const auto source = (std::int64_t) region.toSource ((double) frame);

        const float weight = table->prototypeAt ((position - (double) i) * perFrame);
        sumWeights += weight;

        if (source >= 0 && source < region.numFrames)
        {
            sumLeft += weight * left[source];
            sumRight += weight * right[source];
        }
    }

    return { sumLeft / sumWeights, sumRight / sumWeights };
}

StereoFrame SampleReader::readCrossfade (const SampleRegion& region, double position, const Speed& speed) const
{
    const double progress = std::min (1.0, 1.0 - ((double) region.loopEnd - position) / (double) region.crossfade);
    const float out = (float) std::cos (0.5 * pi * progress), in = (float) std::sin (0.5 * pi * progress);
    const float gain = 1.0f / std::sqrt (1.0f + 2.0f * region.similarity * out * in);
    const auto a = readSource (region.toSource (position), speed);
    const auto b = readSource (region.toSource (position - (double) region.loopLength()), speed);
    return { gain * (out * a.left + in * b.left), gain * (out * a.right + in * b.right) };
}
}
