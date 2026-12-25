#include "ReverbAnalysis.h"
#include "dsp/filter/Svf.h"
#include <array>
#include <complex>

namespace spritz::dsp::test
{
namespace
{
void fft (std::vector<std::complex<double>>& x)
{
    const std::size_t n = x.size();

    for (std::size_t i = 1, j = 0; i < n; ++i)
    {
        std::size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;

        if (i < j)
            std::swap (x[i], x[j]);
    }

    for (std::size_t length = 2; length <= n; length *= 2)
    {
        const auto turn = std::polar (1.0, -twoPi / (double) length);

        for (std::size_t start = 0; start < n; start += length)
        {
            std::complex<double> w = 1;

            for (std::size_t i = 0; i < length / 2; ++i, w *= turn)
            {
                const auto a = x[start + i], b = x[start + i + length / 2] * w;
                x[start + i] = a + b;
                x[start + i + length / 2] = a - b;
            }
        }
    }
}
}

double reverbTime (const std::vector<float>& response, double centerHz, double sampleRate)
{
    const double edge = std::sqrt (2.0);
    std::vector<double> energy (response.size());
    std::array<Svf, 4> filters;
    const std::array<Svf::Coefficients, 4> coefficients
    {
        Svf::Coefficients::highPass (centerHz / edge, 0.5412, sampleRate), Svf::Coefficients::highPass (centerHz / edge, 1.3066, sampleRate),
        Svf::Coefficients::lowPass (centerHz * edge, 0.5412, sampleRate), Svf::Coefficients::lowPass (centerHz * edge, 1.3066, sampleRate)
    };

    for (std::size_t i = 0; i < response.size(); ++i)
    {
        double y = response[i];
        for (std::size_t f = 0; f < filters.size(); ++f)
            y = filters[f].process (y, coefficients[f]);
        energy[i] = y * y;
    }

    for (std::size_t i = energy.size() - 1; i-- > 0;)
        energy[i] += energy[i + 1];

    double sumT = 0, sumD = 0, sumTT = 0, sumTD = 0, count = 0;

    for (std::size_t i = 0; i < energy.size(); ++i)
    {
        const double db = 10.0 * std::log10 (energy[i] / energy[0]);

        if (db < -35.0)
            break;

        if (db <= -5.0)
        {
            const double t = (double) i / sampleRate;
            sumT += t; sumD += db; sumTT += t * t; sumTD += t * db; ++count;
        }
    }

    return -60.0 / ((count * sumTD - sumT * sumD) / (count * sumTT - sumT * sumT));
}

double timeToEchoDensity (const std::vector<float>& response, double density, double sampleRate)
{
    const auto half = (std::size_t) (sampleRate * 0.01), hop = (std::size_t) (sampleRate * 0.001);

    for (std::size_t center = half; center + half < response.size(); center += hop)
    {
        double weightSum = 0, power = 0, outside = 0;
        const auto weight = [&] (std::size_t i) { return 0.5 + 0.5 * std::cos (pi * ((double) i - (double) center) / (double) half); };

        for (std::size_t i = center - half; i <= center + half; ++i)
        {
            weightSum += weight (i);
            power += weight (i) * response[i] * response[i];
        }

        const double deviation = std::sqrt (power / weightSum);

        for (std::size_t i = center - half; i <= center + half; ++i)
            if (std::abs (response[i]) > deviation)
                outside += weight (i);

        if (outside / weightSum / std::erfc (std::sqrt (0.5)) >= density)
            return (double) center / sampleRate;
    }

    return 1.0e9;
}

double strongestResonanceDb (std::span<const float> left, std::span<const float> right, double sampleRate)
{
    const std::size_t size = left.size();
    std::vector<double> power (size / 2);

    for (auto channel : { left, right })
    {
        std::vector<std::complex<double>> x (size);

        for (std::size_t i = 0; i < size; ++i)
            x[i] = channel[i] * (0.5 - 0.5 * std::cos (twoPi * (double) i / (double) size));

        fft (x);

        for (std::size_t i = 0; i < power.size(); ++i)
            power[i] += std::norm (x[i]);
    }

    std::vector<double> total (power.size() + 1, 0.0);

    for (std::size_t i = 0; i < power.size(); ++i)
        total[i + 1] = total[i] + power[i];

    double worst = 0;
    const double binHz = sampleRate / (double) size, edge = std::exp2 (1.0 / 6.0);

    for (auto i = (std::size_t) (100.0 / binHz); (double) i * binHz < 10000.0; ++i)
    {
        const auto low = (std::size_t) ((double) i / edge), high = (std::size_t) ((double) i * edge) + 1;
        const double average = (total[high] - total[low]) / (double) (high - low);
        worst = std::max (worst, power[i] / average);
    }

    return 10.0 * std::log10 (worst);
}

double rms (std::span<const float> x)
{
    double sum = 0;
    for (float v : x)
        sum += (double) v * v;
    return std::sqrt (sum / (double) x.size());
}

double correlation (std::span<const float> a, std::span<const float> b)
{
    double sum = 0;
    for (std::size_t i = 0; i < a.size(); ++i)
        sum += (double) a[i] * b[i];
    return sum / (double) a.size() / (rms (a) * rms (b));
}
}
