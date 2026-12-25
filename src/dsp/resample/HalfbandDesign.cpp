#include "HalfbandDesign.h"
#include "dsp/core/Math.h"
#include "dsp/core/Kaiser.h"
#include <complex>

namespace spritz::dsp
{
std::vector<float> designHalfbandFir (double passband, double attenuationDb)
{
    // Kaiser's estimate of the length, rounded up to 4m - 1 so that the outermost taps aren't zero.
    const double transition = 0.5 - 2.0 * passband;
    const double length = (attenuationDb - 8.0) / (2.285 * twoPi * transition) + 1.0;
    const int m = std::max (2, (int) std::ceil ((length + 1.0) / 4.0));
    const double beta = kaiserBeta (attenuationDb), halfWidth = 2.0 * m;

    std::vector<double> taps ((std::size_t) (2 * m));
    double sum = 0;

    for (int k = 0; k < 2 * m; ++k)
    {
        const double t = 2.0 * k - (2.0 * m - 1.0);
        taps[(std::size_t) k] = sinc (t / 2.0) * kaiserWindow (t / halfWidth, beta);
        sum += taps[(std::size_t) k];
    }

    std::vector<float> result;

    for (double tap : taps)
        result.push_back ((float) (tap / sum));

    return result;
}

namespace
{
double arithmeticGeometricMean (double a, double b)
{
    for (int i = 0; i < 40 && std::abs (a - b) > 1.0e-15 * a; ++i)
    {
        const double mean = 0.5 * (a + b);
        b = std::sqrt (a * b);
        a = mean;
    }

    return a;
}

/** The closed-form elliptic halfband solution, from the theta function series in Valenzuela
    and Constantinides, "Digital signal processing schemes for efficient interpolation and
    decimation", 1983. */
std::vector<double> ellipticHalfband (double passband, int count)
{
    const double edge = std::tan (pi * passband);
    const double k = edge * edge;
    // The nome. The paper's own series for it falls short where the passband ends close to a quarter of the rate.
    const double q = std::exp (-pi * arithmeticGeometricMean (1.0, std::sqrt (1.0 - k * k)) / arithmeticGeometricMean (1.0, k));
    const int order = 2 * count + 1;
    std::vector<double> result;

    for (int index = 1; index <= count; ++index)
    {
        const double angle = pi * index / order;
        double numerator = 0, denominator = 0.5;

        for (int i = 0; i < 12; ++i)
        {
            const double sign = i % 2 == 0 ? 1.0 : -1.0;
            numerator += sign * std::pow (q, i * (i + 1)) * std::sin ((2 * i + 1) * angle);
            denominator -= sign * std::pow (q, (i + 1) * (i + 1)) * std::cos (2 * (i + 1) * angle);
        }

        const double w = std::pow (q, 0.25) * numerator / denominator;
        const double w2 = w * w;
        const double x = std::sqrt ((1.0 - w2 * k) * (1.0 - w2 / k)) / (1.0 + w2);
        result.push_back ((1.0 - x) / (1.0 + x));
    }

    return result;
}

double worstStopbandDb (const std::vector<double>& coefficients, double passband)
{
    double worst = 0;
    constexpr int points = 1000;

    for (int i = 0; i <= points; ++i)
    {
        const double frequency = 0.5 - passband * i / points;
        const auto z1 = std::polar (1.0, -twoPi * frequency);
        const auto z2 = z1 * z1;
        std::complex<double> chain[2] { 1.0, z1 };

        for (std::size_t c = 0; c < coefficients.size(); ++c)
            chain[c % 2] *= (coefficients[c] + z2) / (1.0 + coefficients[c] * z2);

        worst = std::max (worst, 0.5 * std::abs (chain[0] + chain[1]));
    }

    return 20.0 * std::log10 (std::max (worst, 1.0e-15));
}
}

std::vector<double> designHalfbandIir (double passband, double attenuationDb, int mostSections)
{
    for (int count = 2; count < mostSections; count += 2)
        if (auto result = ellipticHalfband (passband, count); worstStopbandDb (result, passband) <= -attenuationDb)
            return result;

    return ellipticHalfband (passband, mostSections);
}
}
