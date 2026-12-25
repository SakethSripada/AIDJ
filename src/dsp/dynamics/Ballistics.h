#pragma once

#include "dsp/core/Math.h"

namespace spritz::dsp
{
/** Smooths the output of a gain computer with separate attack and release times.

    One state follows the target with a one-pole filter whose coefficient depends on the
    direction, so each time constant is exactly the time to cover 63% of a step. The
    alternative of a peak follower feeding an attack filter delays the release by the
    attack time. */
class Ballistics
{
public:
    enum class Attack
    {
        exponential,
        late            // starts slowly, so more of a transient gets through; same 63% time
    };

    struct Settings
    {
        double attack = 1, release = 1;             // one-pole coefficients
        double lateAttack = 1;                      // for each of the two poles
        double slowCharge = 1, slowRelease = 1;     // automatic release
        double chargeUp = 1, chargeDown = 1;        // release that grows with time under compression
        Attack shape = Attack::exponential;
        bool isReleaseAutomatic = false;
        bool doesReleaseGrow = false;

        void setAttack (double seconds, double sampleRate)
        {
            attack = onePoleCoefficient (seconds, sampleRate);

            // Two equal poles in a row cover 63.2% of a step in 2.146 time constants.
            lateAttack = onePoleCoefficient (seconds / 2.146, sampleRate);
        }

        void setRelease (double seconds, double sampleRate)     { release = onePoleCoefficient (seconds, sampleRate); }

        void prepare (double sampleRate)
        {
            slowCharge = onePoleCoefficient (0.1, sampleRate);
            slowRelease = onePoleCoefficient (0.6, sampleRate);
            chargeUp = onePoleCoefficient (1.0, sampleRate);
            chargeDown = onePoleCoefficient (3.0, sampleRate);
        }

        static constexpr double automaticFastRelease = 0.05;    // seconds, for setRelease()
    };

    void reset()                { value = slow = early = charge = 0; }
    double current() const      { return value; }

    /** True once two followers of the same target can't be told apart any more. */
    bool hasConvergedWith (const Ballistics& other) const
    {
        constexpr double tolerance = 1.0e-6;
        return std::abs (value - other.value) < tolerance && std::abs (slow - other.slow) < tolerance
            && std::abs (early - other.early) < tolerance && std::abs (charge - other.charge) < tolerance;
    }

    /** The rates speed up attack and release for this sample. */
    double next (double target, const Settings& s, double attackRate = 1, double releaseRate = 1)
    {
        const bool isLate = s.shape == Attack::late;
        early = isLate && target > early ? early + s.lateAttack * (target - early) : target;

        if (s.isReleaseAutomatic)
            slow += (target * slowShare > slow ? s.slowCharge : s.slowRelease) * (target * slowShare - slow);
        else
            slow = value;               // so that switching it on carries on from here

        const double wanted = isLate ? early : target;

        if (wanted > value)
        {
            value += faster (isLate ? s.lateAttack : s.attack, attackRate) * (wanted - value);
        }
        else
        {
            const double rate = s.doesReleaseGrow ? releaseRate / (1.0 + longestRelease * charge) : releaseRate;
            value += faster (s.release, rate) * (target - value);

            // Sustained compression charges the slow follower, which then holds most of the
            // reduction. A single hit barely charges it and recovers at the fast rate.
            if (s.isReleaseAutomatic)
                value = std::max (value, slow);
        }

        const double active = target > 0.5 ? 1.0 : 0.0;
        charge += (active > charge ? s.chargeUp : s.chargeDown) * (active - charge);
        return value;
    }

private:
    /** The coefficient of a one-pole filter running `rate` times as fast. */
    static double faster (double coefficient, double rate)
    {
        return rate == 1.0 ? coefficient : 1.0 - std::pow (1.0 - coefficient, rate);
    }

    static constexpr double slowShare = 0.6, longestRelease = 3.0;
    double value = 0, slow = 0, early = 0, charge = 0;
};
}
