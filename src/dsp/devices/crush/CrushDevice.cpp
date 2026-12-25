#include "CrushDevice.h"
#include "dsp/core/Denormals.h"

namespace spritz::dsp
{
using namespace crush;

namespace
{
constexpr double mu = 255.0;
const double muLog = std::log1p (mu);

float compress (float x)        { return std::copysign ((float) (std::log1p (mu * std::abs (x)) / muLog), x); }
float expand (float y)          { return std::copysign ((float) (std::expm1 (std::abs (y) * muLog) / mu), y); }

/** Between b and c, from the four points around. t is 0 at b. */
float cubic (float a, float b, float c, float d, float t)
{
    return b + 0.5f * t * (c - a + t * (2.0f * a - 5.0f * b + 4.0f * c - d + t * (3.0f * (b - c) + d - a)));
}
}

CrushDevice::CrushDevice()
{
    for (std::size_t i = 0; i < table.size(); ++i)
        setParameter (i, table[i].defaultValue);
}

void CrushDevice::prepare (const Setup& setup)
{
    sampleRate = setup.sampleRate;
    (void) StepTable::shared();
    for (auto* s : { &gain, &holding, &filtering }) s->prepare (sampleRate, 0.02);
    rate.prepare (sampleRate / updateInterval, 0.03);
    levelRelease = (float) onePoleCoefficient (0.02, sampleRate);
    outputFilter.prepare (sampleRate);
    dryWet.prepare (sampleRate);
    bypassFade.prepare (sampleRate, setup.maxBlockSize, latency);
    reset();
}

void CrushDevice::reset()
{
    for (auto* s : { &gain, &holding, &filtering }) s->snap (s->targetValue());
    note = 60;
    updateRate();
    rate.snap (rate.targetValue());
    holding.snap (holding.targetValue());
    untilNext = 1;
    untilUpdate = 0;
    level = 0;

    for (std::size_t c = 0; c < channels.size(); ++c)
    {
        channels[c] = {};
        channels[c].random = Random (c + 1);
    }

    for (auto& f : inputFilter) f.reset();
    random = Random (3);
    position = 0;
    outputFilter.reset();
    dryWet.reset();
    bypassFade.reset();
}

void CrushDevice::updateRate()
{
    const double tracked = values[followNotes] >= 0.5f ? std::exp2 ((note - 60.0) / 12.0) : 1.0;
    const double wanted = std::clamp (values[crush::rate] * tracked, 20.0, sampleRate);
    rate.setTarget ((float) wanted);
    holding.setTarget (values[crush::rate] < fullRate && wanted < sampleRate ? 1.0f : 0.0f);
}

void CrushDevice::setParameter (std::size_t index, float value)
{
    values[index] = value;

    switch ((Parameter) index)
    {
        case drive:         gain.setTarget (dbToGain (value)); break;
        case bits:          quantum = std::exp2 (1.0f - value); break;
        case crush::rate:
        case followNotes:   updateRate(); break;
        case cleanInput:    filtering.setTarget (value); break;
        case highCut:       outputFilter.setHighCut (value, value < highCutOff); break;
        case mix:           dryWet.setMixPercent (value); break;
        case output:        dryWet.setOutputDb (value); break;
        case bypass:        bypassFade.setBypassed (value >= 0.5f); break;
        case scale: case dither: case jitter: case smooth: case numParameters: break;
    }
}

float CrushDevice::quantize (float x, Channel& channel, float ditherNoise) const
{
    const bool isLogarithmic = (Steps) (int) values[scale] == Steps::logarithmic;
    float y = std::clamp (x, -1.0f, 1.0f);
    if (isLogarithmic) y = compress (y);

    // Two random numbers make the noise the same everywhere between two steps.
    if (ditherNoise > 0) y += ditherNoise * 0.5f * quantum * (channel.random.bipolar() + channel.random.bipolar());

    // Neither the dither nor rounding may pass full scale, which logarithmic steps would turn into a blast.
    y = std::clamp (quantum * std::round (y / quantum), -1.0f, 1.0f);
    return isLogarithmic ? expand (y) : y;
}

/** Takes a sample `before` samples ahead of the input that stands at the lookahead now. */
void CrushDevice::sampleAt (double before)
{
    const float smoothing = values[smooth] * 0.01f;

    for (auto& c : channels)
    {
        const auto& r = c.recent;
        const float exact = cubic (r[4], r[3], r[2], r[1], (float) (1.0 - before));
        const float next = quantize (std::lerp (r[lookahead], exact, smoothing), c, noise);

        std::array<float, 2 * StepTable::reach> ripple {};
        StepTable::shared().add (before, smoothing * (next - c.held), ripple.data());
        for (std::size_t i = 0; i < ripple.size(); ++i)
            c.output[(position + i) % ringSize] += ripple[i];

        c.held = next;
    }
}

void CrushDevice::updateFilter()
{
    const double hz = std::min (0.42 * sampleRate / step, 0.45 * sampleRate), g = std::tan (pi * hz / sampleRate);
    inputShape[0] = StereoSection::Coefficients::fromSvf (g, 1.0 / 0.5412, 0, 0, 1);
    inputShape[1] = StereoSection::Coefficients::fromSvf (g, 1.0 / 1.3066, 0, 0, 1);
}

/** Takes in one sample, and does what falls due at the lookahead. */
void CrushDevice::advance (float left, float right)
{
    if (const float amount = filtering.next(); amount > 0)
    {
        const Double2 x (left, right), y = inputFilter[1].process (inputFilter[0].process (x, inputShape[0]), inputShape[1]);
        const Double2 blended = blend (x, y, amount);
        left = (float) blended.first();
        right = (float) blended.second();
    }

    const float input[] { left, right };
    const float loudest = std::max (std::abs (left), std::abs (right));
    level += loudest > level ? loudest - level : (loudest - level) * levelRelease;
    noise = values[dither] * 0.01f * std::min (1.0f, level * 1.0e4f);           // gone 80 dB below full scale

    for (std::size_t c = 0; c < channels.size(); ++c)
    {
        auto& recent = channels[c].recent;
        std::copy_backward (recent.begin(), recent.end() - 1, recent.end());
        recent[0] = input[c];
    }

    untilNext -= 1.0;

    if (untilNext <= 0)
    {
        sampleAt (std::min (-untilNext, 1.0));
        const double uneven = 1.0 + 0.6 * values[jitter] * 0.01 * random.bipolar();
        untilNext = std::max (untilNext + step * uneven, 0.0);
    }

    // Only heard near the full rate, and during the fade there and back.
    const bool isDirectHeard = holding.isMoving() || holding.targetValue() < 1.0f;

    for (auto& c : channels)
    {
        const auto now = (position + StepTable::reach) % ringSize;
        c.output[now] += c.held;
        c.direct[now] = isDirectHeard ? quantize (c.recent[lookahead], c, noise) : c.recent[lookahead];
    }
}

void CrushDevice::process (Block& block)
{
    const ScopedNoDenormals noDenormals;

    for (auto* side : { block.left, block.right })
        for (int n = 0; n < block.numSamples; ++n)
            side[n] = isUsable (side[n]) ? side[n] : 0.0f;

    bypassFade.capture (block.left, block.right, block.numSamples);
    auto event = block.events.begin();

    for (int n = 0; n < block.numSamples; ++n)
    {
        for (; event != block.events.end() && event->sampleOffset <= n; ++event)
            if (event->type == NoteEvent::Type::on || event->type == NoteEvent::Type::slide)
            {
                note = event->pitch;
                updateRate();
            }

        if (untilUpdate-- == 0)
        {
            untilUpdate = updateInterval - 1;
            step = sampleRate / rate.next();
            updateFilter();
        }

        const float g = gain.next(), share = holding.next();
        advance (block.left[n] * g, block.right[n] * g);

        std::array<float, 2> y;
        for (std::size_t c = 0; c < y.size(); ++c)
        {
            auto& channel = channels[c];
            y[c] = std::lerp (channel.direct[position], channel.output[position], share);
            channel.output[position] = 0;
        }

        position = (position + 1) % ringSize;
        outputFilter.process (y[0], y[1]);
        dryWet.process (bypassFade.dry (0)[n], bypassFade.dry (1)[n], y[0], y[1]);
        block.left[n] = y[0];
        block.right[n] = y[1];
    }

    bypassFade.apply (block.left, block.right, block.numSamples);
}
}
