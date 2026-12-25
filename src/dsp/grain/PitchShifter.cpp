#include "PitchShifter.h"
#include "dsp/grain/Grains.h"
#include <cmath>

namespace spritz::dsp
{
namespace
{
constexpr double lowestNoteHz = 50;                     // whose waves can still be lined up
constexpr double easing = 1.0 / 32;                     // how gently a reader slows down behind the present
constexpr int margin = 4;                               // of lags on both sides of the first and the rough one

// Of the search, at 48 kHz. Higher rates skip more frames, so that the same time is compared with the same work.
constexpr int roughStep = 4, fineStride = 3, fineCount = 192;
constexpr int gatheredPerSample = 32, lagsPerSample = 4;
constexpr float clearlyBetter = 1.0e-4f;                // or silence and noise would add delay
}

void PitchShifter::prepare (double sampleRate, double grainSeconds)
{
    const double length = grainSeconds * sampleRate;
    fadeLength = std::max (16, (int) (length / 3));
    stepLength = std::max (fadeLength + 1, (int) (length * 2 / 3));
    longestLag = (int) (sampleRate / lowestNoteHz);
    scale = std::max (1, (int) std::lround (sampleRate / 48000.0));

    const int numLags = longestLag / (scale * roughStep) + 1, toGather = roughCount + numLags - 1 + roughCount;
    const int exactLags = scale > 1 ? 2 * scale - 1 : 0;
    searchLength = (toGather + gatheredPerSample - 1) / gatheredPerSample + (numLags + lagsPerSample - 1) / lagsPerSample + 2 * margin - 1 + exactLags + 2;
    stepLength = std::max (stepLength, searchLength + 1);
    glide = onePoleCoefficient (0.005, sampleRate);

    const double fastest = std::exp2 (mostSemitones / 12.0);
    const int compared = scale * std::max (roughStep * roughCount, fineStride * fineCount);
    recording.prepare ((int) (fastest * (stepLength + fadeLength + searchLength)) + 2 * longestLag + compared, 1);

    for (auto& channel : past)
        channel.assign ((std::size_t) (numLags - 1 + roughCount), 0.0f);

    reset();
}

void PitchShifter::reset()
{
    recording.reset();
    speed = wantedSpeed;
    cutoff = recording.speedFor (speed);
    age = stepLength;                                   // begin with a fresh grain
    search = {};
    position = fadingPosition = 0;
    likeness = 1;
}

void PitchShifter::setSemitones (float semitones)
{
    wantedSpeed = std::exp2 (std::clamp (semitones, -mostSemitones, mostSemitones) / 12.0);
}

StereoFrame PitchShifter::process (float left, float right)
{
    recording.write (left, right);

    if (speed != wantedSpeed)
    {
        speed += (wantedSpeed - speed) * glide;

        if (std::abs (speed - wantedSpeed) < 1.0e-9)
            speed = wantedSpeed;

        cutoff = recording.speedFor (speed);
    }

    if (age == stepLength - searchLength)
        beginSearch();

    if (search.stage != Search::Stage::idle)
        continueSearch();

    if (age >= stepLength)
        beginNextGrain();

    auto frame = recording.readFinely (position, cutoff);

    if (age < fadeLength)
    {
        const auto old = recording.readFinely (fadingPosition, cutoff);
        const float in = GrainWindow::ramp (((float) age + 0.5f) / (float) fadeLength), out = 1.0f - in;

        // Waves that agree add up to a steady level by themselves. Others need more in the middle.
        const float level = 1.0f / std::sqrt (in * in + out * out + 2.0f * likeness * in * out);
        frame.left = level * (in * frame.left + out * old.left);
        frame.right = level * (in * frame.right + out * old.right);
        fadingPosition = nextPosition (fadingPosition);
    }

    position = nextPosition (position);
    ++age;
    return frame;
}

/** A shift that rises in the middle of a grain can bring it up to the present, where it must
    not go any faster than time. */
double PitchShifter::nextPosition (double from) const
{
    const double room = (double) (recording.written() - 1 - LiveRecording::reach) - from;
    return from + std::min (speed, 1.0 + easing * room);
}

void PitchShifter::beginNextGrain()
{
    if (recording.written() == 1)                       // when there is nothing to compare yet
    {
        position = newestStart (0);
        search.distance = 0;
    }

    // The reader and the place that was found have both moved on since, at the same speed.
    fadingPosition = position;
    position += search.distance;
    age = 0;
}

/** From where a grain that begins after this many samples doesn't run into the present. */
double PitchShifter::newestStart (int samplesAhead) const
{
    return recording.limitStart (1.0e15, speed, 1, samplesAhead + stepLength + fadeLength, 1) - std::max (0.0, speed - 1.0) / easing - margin;
}

//==============================================================================
void PitchShifter::beginSearch()
{
    search.first = (std::int64_t) std::floor (newestStart (searchLength));
    search.reference = (std::int64_t) std::floor (position);
    enter (Search::Stage::gather);
}

/** Goes on with a comparison that starts from the best place so far. */
void PitchShifter::enter (Search::Stage stage)
{
    search.stage = stage;
    search.step = 0;
    search.center = search.bestLag;
    search.best = -1;
}

void PitchShifter::continueSearch()
{
    using Stage = Search::Stage;
    const int step = search.step++;

    switch (search.stage)
    {
        case Stage::idle:       return;
        case Stage::gather:     return gather();
        case Stage::rough:      return compareRoughly();

        case Stage::close:
            tryLag (search.center + scale * (step - margin + 1));
            if (step == 2 * margin - 2 && scale > 1) enter (Stage::exact);
            else if (step == 2 * margin - 2)         search.stage = Stage::later;
            return;

        case Stage::exact:
            tryLag (search.center + step - scale + 1);
            if (step == 2 * scale - 2) search.stage = Stage::later;
            return;

        case Stage::later:
            search.later = likenessAt (search.bestLag - 1);
            search.stage = Stage::earlier;
            return;

        case Stage::earlier:
            return finishSearch (likenessAt (search.bestLag + 1));
    }
}

/** Copies what compareRoughly() needs into one place: the past of the reference, then that of all lags. */
void PitchShifter::gather()
{
    const int total = roughCount + (int) past[0].size(), from = (search.step - 1) * gatheredPerSample, to = std::min (total, from + gatheredPerSample);

    for (int i = from; i < to; ++i)
    {
        const bool isWanted = i < roughCount;
        const int place = isWanted ? i : i - roughCount;
        const auto frame = recording.frame ((isWanted ? search.reference : search.first) - place * roughStep * scale);
        (isWanted ? wanted[0].data() : past[0].data())[place] = frame.left;
        (isWanted ? wanted[1].data() : past[1].data())[place] = frame.right;
    }

    if (to == total)
        enter (Search::Stage::rough);
}

void PitchShifter::compareRoughly()
{
    const int numLags = (int) past[0].size() - roughCount + 1, from = (search.step - 1) * lagsPerSample, to = std::min (numLags, from + lagsPerSample);

    for (int lag = from; lag < to; ++lag)
    {
        std::array<float, 4> products {}, powers {};

        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < roughCount; i += 4)
                for (std::size_t j = 0; j < 4; ++j)
                {
                    const float x = past[c][(std::size_t) lag + i + j];
                    products[j] += x * wanted[c][i + j];
                    powers[j] += x * x;
                }

        const float product = products[0] + products[1] + products[2] + products[3];
        const float power = powers[0] + powers[1] + powers[2] + powers[3] + 1.0e-12f;

        // The reference's own power is the same for all of them.
        if (const float likenessThere = product / std::sqrt (power); likenessThere > search.best + clearlyBetter)
        {
            search.best = likenessThere;
            search.bestLag = lag * roughStep * scale;
        }
    }

    if (to == numLags)
        enter (Search::Stage::close);
}

void PitchShifter::tryLag (int lag)
{
    if (lag <= -margin) return;                         // isn't recorded yet

    if (const float likenessThere = likenessAt (lag); likenessThere > search.best + clearlyBetter)
    {
        search.best = likenessThere;
        search.bestLag = lag;
    }
}

void PitchShifter::finishSearch (float earlier)
{
    // The top of a parabola through the best and its neighbors is closer than a whole sample.
    double offset = 0;

    if (const float curvature = search.later + earlier - 2.0f * search.best; search.best < 0.99999f && curvature < 0.0f)
        offset = std::clamp (0.5 * (double) (earlier - search.later) / curvature, -0.5, 0.5);

    search.distance = (double) (search.first - search.bestLag - search.reference) + offset;
    likeness = std::max (0.0f, search.best);
    search.stage = Search::Stage::idle;
}

/** The correlation between the audio before a place and before the reference, from -1 to 1. */
float PitchShifter::likenessAt (int lag) const
{
    float product = 0, powerA = 1.0e-12f, powerB = 1.0e-12f;

    for (int i = 0; i < fineCount; ++i)
    {
        const auto before = i * fineStride * scale;
        const auto x = recording.frame (search.first - lag - before), y = recording.frame (search.reference - before);
        product += x.left * y.left + x.right * y.right;
        powerA += x.left * x.left + x.right * x.right;
        powerB += y.left * y.left + y.right * y.right;
    }

    return product / std::sqrt (powerA * powerB);
}
}
