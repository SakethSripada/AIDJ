#pragma once

#include "dsp/control/Curve.h"
#include <algorithm>
#include <cstdint>

namespace spritz::dsp
{
/** Stage lengths are in samples, levels from 0 to 1. Bends are those of exponentialCurve().
    Shared by all voices, and safe to change while they sound. */
struct EnvelopeSettings
{
    /** The attack heads for 1.3 times its goal, like the capacitor of an analog envelope. */
    static constexpr double analogAttack = 1.4663;

    /** A fall that covers 60 dB in its time. */
    static constexpr double analogFall = 6.9088;

    int delay = 0, attack = 1, hold = 0, decay = 1, release = 1;
    double sustain = 1;
    double attackBend = analogAttack, fallBend = analogFall;

    /** Per sample; how quickly the level follows a moving sustain knob. */
    double sustainFollow = 0.005;

    struct Seconds
    {
        double attack = 0, hold = 0, decay = 0, release = 0;
    };

    static EnvelopeSettings from (const Seconds& times, double sustain, double sampleRate)
    {
        const auto samples = [sampleRate] (double seconds) { return (int) std::lround (seconds * sampleRate); };
        EnvelopeSettings s;
        s.attack = samples (times.attack);
        s.hold = samples (times.hold);
        s.decay = samples (times.decay);
        s.release = samples (times.release);
        s.sustain = sustain;
        return s;
    }
};

/** Delay, attack, hold, decay, sustain and release. Every stage starts from the current level,
    so a retrigger or an early release never jumps. The state is small and copyable: copy it
    and advance the copy to look ahead. */
class Envelope
{
public:
    enum class Stage : std::uint8_t { idle, delay, attack, hold, decay, sustain, release };

    void reset()                            { *this = {}; }
    void start (const EnvelopeSettings&);
    void release (const EnvelopeSettings&);

    /** Moves on by a number of samples. */
    void advance (int samples, const EnvelopeSettings&);

    /** Moves on and writes the level at each sample, starting with the current one. */
    void render (float* output, int samples, const EnvelopeSettings&);

    /** Moves on by one sample and returns the level there. */
    double next (const EnvelopeSettings& settings)
    {
        if (isWaiting (settings))
            return current;

        followLength (settings);
        step (settings);
        return current;
    }

    double level() const                    { return current; }
    Stage stage() const                     { return currentStage; }
    bool isActive() const                   { return currentStage != Stage::idle; }
    bool isRising() const                   { return currentStage == Stage::delay || currentStage == Stage::attack; }

    /** At zero with nothing left to come, unless the sustain is raised or the envelope restarts. */
    bool hasEnded (const EnvelopeSettings& settings) const
    {
        return current == 0.0 && (currentStage == Stage::idle || currentStage == Stage::release
                                   || (currentStage == Stage::sustain && settings.sustain == 0.0));
    }

private:
    /** True when the next sample will be the same as this one, and every one after it. */
    bool isWaiting (const EnvelopeSettings& settings) const
    {
        return currentStage == Stage::idle || (currentStage == Stage::sustain && current == settings.sustain);
    }

    void enter (Stage, const EnvelopeSettings&);
    void enterNext (const EnvelopeSettings&);

    /** Call before moving on, in case the stage's time has changed. */
    void followLength (const EnvelopeSettings& settings)
    {
        if (length > 0 && lengthOf (currentStage, settings) != requested)
            changeLength (lengthOf (currentStage, settings));
    }

    static int lengthOf (Stage, const EnvelopeSettings&);
    void changeLength (int newLength);
    void step (const EnvelopeSettings&);
    void updateSeries();

    Stage currentStage = Stage::idle;
    int position = 0, length = 0, requested = 0;
    double current = 0, from = 0, to = 0, bend = 0;
    double share = 1;                       // of the stage that `length` covers, less than 1 after a change
    double ratio = 1, offset = 0;           // each sample's level from the last, within a stage
};
}
