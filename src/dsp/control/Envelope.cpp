#include "dsp/control/Envelope.h"

namespace spritz::dsp
{
int Envelope::lengthOf (Stage stage, const EnvelopeSettings& settings)
{
    switch (stage)
    {
        case Stage::delay:      return settings.delay;
        case Stage::attack:     return std::max (1, settings.attack);
        case Stage::hold:       return settings.hold;
        case Stage::decay:      return std::max (1, settings.decay);
        case Stage::release:    return std::max (1, settings.release);
        case Stage::sustain:
        case Stage::idle:       break;
    }

    return 0;
}

void Envelope::start (const EnvelopeSettings& settings)     { enter (Stage::delay, settings); }

void Envelope::release (const EnvelopeSettings& settings)
{
    if (isActive() && currentStage != Stage::release)
        enter (Stage::release, settings);
}

void Envelope::enter (Stage stage, const EnvelopeSettings& settings)
{
    currentStage = stage;
    from = to = current;
    bend = 0;
    position = 0;
    length = requested = lengthOf (stage, settings);
    share = 1;

    if (stage == Stage::attack)         { to = 1; bend = settings.attackBend; }
    else if (stage == Stage::decay)     { to = settings.sustain; bend = settings.fallBend; }
    else if (stage == Stage::release)   { to = 0; bend = settings.fallBend; }
    else if (stage == Stage::idle)      { current = 0; }

    if (length == 0 && stage != Stage::sustain && stage != Stage::idle)
        enterNext (settings);
    else
        updateSeries();
}

void Envelope::enterNext (const EnvelopeSettings& settings)
{
    current = to;

    switch (currentStage)
    {
        case Stage::delay:      return enter (Stage::attack, settings);
        case Stage::attack:     return enter (Stage::hold, settings);
        case Stage::hold:       return enter (Stage::decay, settings);
        case Stage::decay:      return enter (Stage::sustain, settings);
        case Stage::release:    return enter (Stage::idle, settings);
        case Stage::sustain:
        case Stage::idle:       break;
    }
}

/** The curve is a geometric series, so each sample follows from the last. */
void Envelope::updateSeries()
{
    ratio = 1;
    offset = 0;

    if (from == to || length == 0)
        return;

    if (std::abs (bend) < 1.0e-4)
    {
        offset = (to - from) / length;
        return;
    }

    ratio = std::exp (-bend / length);
    offset = (from * -std::expm1 (-bend) + (to - from)) * std::expm1 (-bend / length) / std::expm1 (-bend);
}

/** When a stage's time changes while it runs, what is left of it takes the same share of the
    new time. The rest of an exponential is an exponential too, so nothing jumps. */
void Envelope::changeLength (int newLength)
{
    // Turning a long attack right down in the middle of it would otherwise click.
    constexpr int shortestChange = 192;

    const double rest = 1.0 - (double) position / length;
    const int planned = length - position;
    share *= rest;
    bend *= rest;
    from = current;
    position = 0;
    requested = newLength;
    length = std::max ({ 1, (int) std::lround (newLength * share), std::min (planned, shortestChange) });
    updateSeries();
}

void Envelope::step (const EnvelopeSettings& settings)
{
    if (currentStage == Stage::sustain)
    {
        current += (settings.sustain - current) * settings.sustainFollow;

        if (std::abs (settings.sustain - current) < 1.0e-7)
            current = settings.sustain;

        return;
    }

    current = current * ratio + offset;

    if (++position >= length)
        enterNext (settings);
}

void Envelope::advance (int samples, const EnvelopeSettings& settings)
{
    followLength (settings);

    while (samples > 0 && ! isWaiting (settings))
    {
        if (currentStage == Stage::sustain)
        {
            current = settings.sustain + (current - settings.sustain) * std::pow (1.0 - settings.sustainFollow, samples);

            if (std::abs (current - settings.sustain) < 1.0e-7)
                current = settings.sustain;

            return;
        }

        const int count = std::min (samples, length - position);
        position += count;
        samples -= count;
        current = from + (to - from) * exponentialCurve ((double) position / length, bend);

        if (position >= length)
            enterNext (settings);
    }
}

void Envelope::render (float* output, int samples, const EnvelopeSettings& settings)
{
    followLength (settings);

    for (int i = 0; i < samples;)
    {
        if (isWaiting (settings))
        {
            std::fill (output + i, output + samples, (float) current);
            return;
        }

        if (currentStage == Stage::sustain)
        {
            output[i++] = (float) current;
            step (settings);
            continue;
        }

        const int count = std::min (samples - i, length - position);
        double y = current;

        for (int n = 0; n < count; ++n)
        {
            output[i + n] = (float) y;
            y = y * ratio + offset;
        }

        i += count;
        position += count;
        current = y;

        if (position >= length)
            enterNext (settings);
    }
}
}
