#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/filter/Svf.h"

namespace spritz::dsp
{
/** A stereo low cut and high cut, 12 dB per octave each. At the end of its range a cut is
    switched out completely, which matters inside a feedback loop. */
class BandLimiter
{
public:
    BandLimiter()                               { resonance.snap (0.70710678f); }

    void prepare (double rate)
    {
        sampleRate = rate;
        low.prepare (rate);
        high.prepare (rate);
        resonance.prepare (rate, 0.02);
        reset();
    }

    void reset()
    {
        low.reset();
        high.reset();
        resonance.snap (resonance.targetValue());
        updateCoefficients();
    }

    void setLowCut (float hz, bool enabled)     { low.set (hz, enabled); }
    void setHighCut (float hz, bool enabled)    { high.set (hz, enabled); }

    /** Q at both corners; 0.7071 is flat. */
    void setQ (float q)                         { resonance.setTarget (q); }

    void process (float& left, float& right)
    {
        if (low.frequency.isMoving() || high.frequency.isMoving() || resonance.isMoving())
            updateCoefficients();

        low.process (left, right);
        high.process (left, right);
    }

private:
    struct Cut
    {
        FrequencySmoother frequency;
        LinearSmoother amount;
        Svf::Coefficients coefficients;
        Svf left, right;

        void prepare (double rate)      { frequency.prepare (rate, 0.03); amount.prepare (rate, 0.02); }
        void set (float hz, bool on)    { frequency.setTarget (hz); amount.setTarget (on ? 1.0f : 0.0f); }

        void reset()
        {
            left.reset();
            right.reset();
            amount.snap (amount.targetValue());
            frequency.snap (frequency.targetValue());
        }

        void process (float& l, float& r)
        {
            const float a = amount.next();

            if (a == 0.0f)
                return;

            l += a * ((float) left.process (l, coefficients) - l);
            r += a * ((float) right.process (r, coefficients) - r);
        }
    };

    void updateCoefficients()
    {
        const double q = resonance.next();
        low.coefficients = Svf::Coefficients::highPass (low.frequency.next(), q, sampleRate);
        high.coefficients = Svf::Coefficients::lowPass (high.frequency.next(), q, sampleRate);
    }

    double sampleRate = 48000;
    Cut low, high;
    LinearSmoother resonance;
};
}
