#pragma once

#include "dsp/core/FastMath.h"
#include "dsp/core/Math.h"
#include "dsp/dynamics/SlidingMax.h"

namespace spritz::dsp
{
/** Finds how far a sound is into a hit, whatever its level: by how many dB a quick follower is
    ahead of a slow one while the hit starts, and behind one that lets go slowly while it dies. */
class HitFollower
{
public:
    struct Reading { float rising = 0, ringing = 0; };          // dB, 0 for a steady sound

    static constexpr float most = 24.0f;

    void prepare (double rate)
    {
        sampleRate = rate;
        peaks.prepare ((int) std::ceil (peakHoldSeconds * slowestScale * sampleRate) + 1);
        reset();
    }

    void reset()
    {
        peaks.reset();
        quick = slow = shortRing = longRing = silence;
    }

    /** 1 is made for drums, and higher is faster. */
    void setSpeed (double speed)
    {
        const auto over = [&] (double seconds) { return (float) onePoleCoefficient (seconds / speed, sampleRate); };
        quickAttack = over (0.0005);
        slowAttack = over (0.025);
        ringAttack = over (0.001);
        release = over (0.03);
        shortRelease = over (0.04);
        longRelease = over (0.6);
        window = 1 + (int) std::lround (peakHoldSeconds / std::max (speed, 1.0 / slowestScale) * sampleRate);
    }

    Reading next (float level)
    {
        // Holding each peak until the next one keeps the followers still between the waves of a steady
        // sound. Without it they would drift apart and back in every cycle and distort it.
        const float x = peaks.push (level, window) + silence;
        follow (quick, x, quickAttack, release);
        follow (slow, x, slowAttack, release);
        follow (shortRing, x, ringAttack, shortRelease);
        follow (longRing, x, ringAttack, longRelease);
        return { distance (quick, slow), distance (longRing, shortRing) };
    }

private:
    static constexpr float silence = 1.0e-5f;                   // -100 dB; what is quieter counts as nothing
    static constexpr float deadZone = 1.0f;                     // dB that noise wanders by itself
    static constexpr double peakHoldSeconds = 0.01, slowestScale = 4.0;

    static void follow (float& value, float x, float up, float down)    { value += (x > value ? up : down) * (x - value); }

    static float distance (float upper, float lower)
    {
        return std::clamp (fastGainToDb (upper / lower) - deadZone, 0.0f, most);
    }

    double sampleRate = 48000;
    SlidingMax<float> peaks;
    int window = 1;
    float quickAttack = 1, slowAttack = 1, ringAttack = 1, release = 1, shortRelease = 1, longRelease = 1;
    float quick = silence, slow = silence, shortRing = silence, longRing = silence;
};
}
