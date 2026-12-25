#include "SincTable.h"
#include "dsp/core/Kaiser.h"

namespace spritz::dsp
{
namespace
{
constexpr double beta = 10.5;                           // about 104 dB of stopband
constexpr double halfWidth = SincTable::baseTaps / 2;

double windowedSinc (double x)      { return sinc (x) * kaiserWindow (x / halfWidth, beta); }
}

std::vector<float> makeSincRows (const SincRows& shape)
{
    const auto taps = (std::size_t) shape.taps;
    std::vector<float> rows ((std::size_t) (shape.phases + 1) * taps);
    std::vector<double> row (taps);

    for (int phase = 0; phase <= shape.phases; ++phase)
    {
        double sum = 0;

        for (std::size_t tap = 0; tap < taps; ++tap)
        {
            const double distance = (double) tap - (shape.taps / 2 - 1) - (double) phase / shape.phases;
            const double weight = sinc (distance * shape.cutoff) * kaiserWindow (distance / shape.halfWidth, shape.beta);

            // sin (pi n) isn't exactly zero, and reading a whole sample must return it unchanged.
            row[tap] = std::abs (weight) < 1.0e-12 ? 0.0 : weight;
            sum += row[tap];
        }

        // Equal gain at DC for every phase keeps low notes free of phase-rate ripple.
        for (std::size_t tap = 0; tap < taps; ++tap)
            rows[(std::size_t) phase * taps + tap] = (float) (row[tap] / sum);
    }

    return rows;
}

const SincTable& SincTable::shared()
{
    static const SincTable table;
    return table;
}

SincTable::SincTable()
{
    // One spare entry, so a lookup at the last phase can always blend with the next.
    prototype.resize ((std::size_t) (baseTaps / 2 * phases) + 2);

    for (std::size_t i = 0; i < prototype.size(); ++i)
        prototype[i] = (float) (i % phases == 0 && i != 0 ? 0.0 : windowedSinc ((double) i / phases));

    for (std::size_t step = 0; step < banks.size(); ++step)
    {
        const double speed = std::exp2 ((double) step / stepsPerOctave);
        auto& bank = banks[step];
        bank.taps = (int) std::ceil (baseTaps * speed / 4.0 - 1.0e-9) * 4;
        bank.coefficients = makeSincRows ({ bank.taps, phases, 1.0 / speed, halfWidth * speed, beta });
    }
}
}
