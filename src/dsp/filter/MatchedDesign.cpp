#include "MatchedDesign.h"
#include <array>
#include <cstddef>

namespace spritz::dsp
{
namespace
{
struct Node
{
    double w, p;
};

template <std::size_t N>
using Nodes = std::array<Node, N>;

template <std::size_t N>
Nodes<N> nodesAt (std::array<double, N> fractionsOfNyquist)
{
    Nodes<N> nodes;

    for (std::size_t i = 0; i < N; ++i)
    {
        const double w = pi * fractionsOfNyquist[i], s = std::sin (w * 0.5);
        nodes[i] = { w, s * s };
    }

    return nodes;
}

/** Interpolating at some sets of points can give a ratio with a pole or zero in or near the
    audio range, always a near-canceling pair. Moving the points removes it. Only shelves
    with a strong resonance near Nyquist get past the first set. */
const std::array<Nodes<4>, 8> nodeSets {
    nodesAt<4> ({ 0.40, 0.70, 0.86, 0.94 }), nodesAt<4> ({ 0.40, 0.75, 0.80, 0.88 }),
    nodesAt<4> ({ 0.45, 0.74, 0.88, 0.963 }), nodesAt<4> ({ 0.35, 0.65, 0.85, 0.95 }),
    nodesAt<4> ({ 0.30, 0.60, 0.80, 0.93 }), nodesAt<4> ({ 0.25, 0.55, 0.75, 0.90 }),
    nodesAt<4> ({ 0.50, 0.78, 0.90, 0.97 }), nodesAt<4> ({ 0.30, 0.75, 0.84, 0.90 }) };

/** Where a candidate is judged, away from the points it passes through. */
const auto checkpoints = nodesAt<3> ({ 0.58, 0.81, 0.905 });

/** Good enough to stop looking: 0.05 dB, as a ratio of squared magnitudes. */
constexpr double goodEnough = 0.012;

/** Sampling would fold a resonance above Nyquist back down. It is held at Nyquist instead,
    and damped by this share of its distance from there. The correction takes up the rest.
    Which value leaves it the least to do depends on the filter, so there are a few to try. */
constexpr std::array dampingBeyondNyquist { 0.5, 0.15, 1.5, 0.0, 0.9, 0.3, 2.5 };

bool isBeyondNyquist (double c2, double c1, double c0, double w0)
{
    return c0 != 0 && c2 != 0 && w0 * w0 * (c0 / c2 - c1 * c1 / (4 * c2 * c2)) > pi * pi;
}

/** The images of the roots of c2 s² + c1 s + c0 under z = exp (s). */
DigitalQuadratic mapRoots (double c2, double c1, double c0, double w0, double beyondNyquist)
{
    if (c2 == 0 && c1 == 0)
        return {};

    if (c2 == 0 && c0 == 0)
        return { 0, 2, 1, 0 };                                  // one zero at DC

    if (c2 == 0)
    {
        const double root = std::exp (-w0 * c0 / c1);
        return { -std::expm1 (-w0 * c0 / c1), 1 + root, 1, 0 };
    }

    if (c1 == 0 && c0 == 0)
        return { 0, 4, 0, 1 };                                  // two zeros at DC

    const double natural = w0 * std::sqrt (c0 / c2);
    const double damping = c1 / (2.0 * std::sqrt (c0 * c2));

    if (damping > 1.0)
    {
        const double spread = std::sqrt (damping * damping - 1.0);
        const double slow = natural / (damping + spread), fast = natural * (damping + spread);
        return { std::expm1 (-slow) * std::expm1 (-fast), (1 + std::exp (-slow)) * (1 + std::exp (-fast)),
                 -std::expm1 (-slow - fast), std::exp (-slow - fast) };
    }

    double decay = natural * damping, angle = natural * std::sqrt (1.0 - damping * damping);

    if (angle > pi)
    {
        decay = std::hypot (decay, beyondNyquist * (angle - pi));
        angle = pi;
    }

    const double radius = std::exp (-decay), loss = std::expm1 (-decay);
    const double s = std::sin (angle * 0.5), c = std::cos (angle * 0.5);
    return { loss * loss + 4 * radius * s * s, loss * loss + 4 * radius * c * c,
             -std::expm1 (-2 * decay), radius * radius };
}

/** 1 + linear p + square p², which must be positive for p from 0 to 1. */
struct Quadratic
{
    double linear = 0, square = 0;

    double operator() (double p) const      { return 1 + p * (linear + p * square); }

    bool isPositive() const
    {
        constexpr double least = 1.0e-4;

        if (! (1 + linear + square > least))
            return false;

        const double lowest = -linear / (2 * square);
        return ! (square > 0 && lowest > 0 && lowest < 1) || (*this) (lowest) > least;
    }

    DigitalQuadratic factorize() const
    {
        DigitalQuadratic q;
        q.nyquist = std::sqrt (1 + linear + square);
        q.product = square / 16.0;
        q.difference = std::sqrt (std::max (0.0, 0.25 * (1 + q.nyquist) * (1 + q.nyquist) - 4.0 * q.product));
        return q;
    }
};

struct Ratio
{
    Quadratic above, below;
    double operator() (double p) const      { return above (p) / below (p); }
    bool isPositive() const                 { return above.isPositive() && below.isPositive(); }
};

/** Solves an N x N system by elimination with row pivoting. Returns zeros if it is singular. */
template <std::size_t N>
std::array<double, N> solve (std::array<std::array<double, N + 1>, N> m)
{
    for (std::size_t column = 0; column < N; ++column)
    {
        std::size_t pivot = column;

        for (std::size_t row = column + 1; row < N; ++row)
            if (std::abs (m[row][column]) > std::abs (m[pivot][column]))
                pivot = row;

        if (std::abs (m[pivot][column]) < 1.0e-14)
            return {};

        std::swap (m[pivot], m[column]);

        for (std::size_t row = column + 1; row < N; ++row)
        {
            const double factor = m[row][column] / m[column][column];

            for (std::size_t i = column; i <= N; ++i)
                m[row][i] -= factor * m[column][i];
        }
    }

    std::array<double, N> x {};

    for (std::size_t row = N; row-- > 0;)
    {
        double sum = m[row][N];

        for (std::size_t i = row + 1; i < N; ++i)
            sum -= m[row][i] * x[i];

        x[row] = sum / m[row][row];
    }

    return x;
}

using Values = std::array<double, 4>;

/** The ratio through all four points. */
Ratio throughFour (const Nodes<4>& nodes, const Values& r)
{
    std::array<std::array<double, 5>, 4> m;

    for (std::size_t i = 0; i < 4; ++i)
    {
        const double p = nodes[i].p;
        m[i] = { p, p * p, -r[i] * p, -r[i] * p * p, r[i] - 1 };
    }

    const auto x = solve<4> (m);
    return { { x[0], x[1] }, { x[2], x[3] } };
}

/** The ratio of a degree 2 and a degree 1 polynomial (or the reverse) through three points. */
Ratio throughThree (const Nodes<4>& nodes, const Values& r, bool invert)
{
    std::array<std::array<double, 4>, 3> m;
    constexpr std::array<std::size_t, 3> used { 0, 2, 3 };

    for (std::size_t i = 0; i < 3; ++i)
    {
        const double p = nodes[used[i]].p, value = invert ? 1 / r[used[i]] : r[used[i]];
        m[i] = { p, p * p, -value * p, value - 1 };
    }

    const auto x = solve<3> (m);
    const Quadratic square { x[0], x[1] }, line { x[2], 0 };
    return invert ? Ratio { line, square } : Ratio { square, line };
}

Ratio throughTwo (const Nodes<4>& nodes, const Values& r)
{
    std::array<std::array<double, 3>, 2> m;

    for (std::size_t i = 0; i < 2; ++i)
    {
        const double p = nodes[1 + 2 * i].p, value = r[1 + 2 * i];
        m[i] = { p, -value * p, value - 1 };
    }

    const auto x = solve<2> (m);
    return { { x[0], 0 }, { x[1], 0 } };
}

/** What sampling leaves to correct: the analog squared magnitude over the main section's. */
template <std::size_t N>
std::array<double, N> remainingError (const AnalogSection& analog, const MatchedSection::Biquad& main, double w0, const Nodes<N>& nodes)
{
    std::array<double, N> error;

    for (std::size_t i = 0; i < N; ++i)
    {
        double w = nodes[i].w, p = nodes[i].p;

        // On the center of a notch this would be zero over zero.
        if (std::abs (w - w0) < 1.0e-4)
        {
            w = w0 + 1.0e-4;
            p = std::sin (w * 0.5) * std::sin (w * 0.5);
        }

        error[i] = analog.magnitudeSquared (w / w0) / main.magnitudeSquared (p);
    }

    return error;
}

struct Correction
{
    Ratio ratio;
    double error = 1.0e300;             // relative, in squared magnitude

    bool isGood() const                 { return error < goodEnough; }
};

Correction findCorrection (const AnalogSection& analog, const MatchedSection::Biquad& main, double w0, std::size_t firstSet)
{
    const auto wanted = remainingError (analog, main, w0, checkpoints);
    Correction best;

    const auto consider = [&] (const Ratio& candidate)
    {
        if (! candidate.isPositive())
            return;

        double error = 0;

        for (std::size_t i = 0; i < checkpoints.size(); ++i)
            error = std::max (error, std::abs (candidate (checkpoints[i].p) / wanted[i] - 1));

        if (error < best.error)
            best = { candidate, error };
    };

    for (std::size_t i = 0; i < nodeSets.size(); ++i)
    {
        const auto& nodes = nodeSets[(firstSet + i) % nodeSets.size()];
        consider (throughFour (nodes, remainingError (analog, main, w0, nodes)));

        if (best.isGood())
            return best;
    }

    // The few shapes left over do better with a simpler ratio.
    const auto& nodes = nodeSets[0];
    const auto r = remainingError (analog, main, w0, nodes);
    consider (throughThree (nodes, r, false));
    consider (throughThree (nodes, r, true));
    consider (throughTwo (nodes, r));
    consider ({});
    return best;
}
}

StereoSection::Coefficients MatchedSection::Biquad::coefficients() const
{
    const auto& n = numerator;
    const auto& d = denominator;
    const double center = std::sqrt (d.dc * d.nyquist);
    return StereoSection::Coefficients::fromSvf (std::sqrt (d.dc / d.nyquist), 2.0 * d.difference / center,
                                                 gain * n.nyquist / d.nyquist,
                                                 gain * 2.0 * n.difference / center,
                                                 gain * n.dc / d.dc);
}

MatchedSection designMatched (const AnalogSection& analog, double w0, int indexInChain)
{
    const bool hasChoice = isBeyondNyquist (analog.n2, analog.n1, analog.n0, w0)
                        || isBeyondNyquist (analog.d2, analog.d1, analog.d0, w0);
    MatchedSection result;
    Correction best;

    for (double beyondNyquist : dampingBeyondNyquist)
    {
        MatchedSection::Biquad main;
        main.numerator = mapRoots (analog.n2, analog.n1, analog.n0, w0, beyondNyquist);
        main.denominator = mapRoots (analog.d2, analog.d1, analog.d0, w0, beyondNyquist);

        // Match the gain at DC, or its slope there for a filter with zeros at DC.
        double numeratorAtDc = analog.n0 / main.numerator.dc;

        if (analog.n0 == 0)
            numeratorAtDc = analog.n1 != 0 ? analog.n1 / w0 : analog.n2 / (w0 * w0);

        main.gain = numeratorAtDc * main.denominator.dc / analog.d0;
        const auto correction = findCorrection (analog, main, w0, (std::size_t) (indexInChain % 2));

        if (correction.error < best.error)
        {
            best = correction;
            result.main = main;
        }

        if (best.isGood() || ! hasChoice)
            break;
    }

    result.correction.numerator = best.ratio.above.factorize();
    result.correction.denominator = best.ratio.below.factorize();
    return result;
}

MatchedSection designAllPass (double q, double w0)
{
    MatchedSection result;
    const double g = std::tan (w0 * 0.5), k = 1.0 / q;
    result.main.denominator = { g * g, 1, g * k * 0.5, 0 };
    result.main.numerator = { g * g, 1, -g * k * 0.5, 0 };
    return result;
}
}
