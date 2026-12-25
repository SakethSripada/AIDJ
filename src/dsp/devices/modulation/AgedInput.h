#pragma once

#include "ModulationParameters.h"
#include "dsp/control/Smoother.h"
#include "dsp/core/Random.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/filter/StereoSection.h"
#include "dsp/nonlinear/SoftSaturator.h"

namespace spritz::dsp::modulation
{
/** What happens to sound on its way into a chain of analog delay chips: it loses treble, its peaks
    are rounded, and a noise comes along that breathes with its level. */
class AgedInput
{
public:
    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        amount.prepare (sampleRate, 0.03);
        release = onePoleCoefficient (0.03, sampleRate);
        filter.prepare (sampleRate);
    }

    void reset (const Values& values)
    {
        set (values);
        amount.snap (amount.targetValue());
        filter.reset();
        lowPass.reset();
        saturator.reset();
        random = Random (7);
        level = 0;
        update (amount.targetValue());
    }

    /** Once per tick. */
    void set (const Values& values)
    {
        amount.setTarget (values[modulation::age] * 0.01f);
        filter.setHighCut (values[highCut], values[highCut] < highCutOff);
    }

    void process (float& left, float& right)
    {
        filter.process (left, right);

        const bool isMoving = amount.isMoving();
        const float age = amount.next();
        if (isMoving) update (age);
        if (age == 0.0f) return;

        const Double2 clean (left, right);
        const double loudest = std::max (std::abs (left), std::abs (right));
        level += loudest > level ? loudest - level : (loudest - level) * release;
        const Double2 noise = Double2 (random.bipolar(), random.bipolar()) * (level * noiseGain);
        const Double2 worn = lowPass.process (saturator.process (clean * drive + noise * drive) * (1.0 / drive), shape);

        // The filters turn the phase, so the first tenth of the knob fades them in.
        const Double2 y = clean + (worn - clean) * std::min (1.0, age * 10.0);
        left = (float) y.first();
        right = (float) y.second();
    }

private:
    void update (float age)
    {
        drive = 1.0 + 2.5 * age;
        noiseGain = 0.006 * age * age;
        const double hz = std::min (0.45 * sampleRate, 16000.0 * std::exp2 (-2.4 * age));
        shape = StereoSection::Coefficients::fromSvf (std::tan (pi * hz / sampleRate), 1.0 / 0.7071, 0, 0, 1);
    }

    double sampleRate = 48000, release = 1, level = 0, drive = 1, noiseGain = 0;
    LinearSmoother amount;
    BandLimiter filter;
    StereoSection lowPass;
    StereoSection::Coefficients shape;
    SoftSaturator saturator;
    Random random { 7 };
};
}
