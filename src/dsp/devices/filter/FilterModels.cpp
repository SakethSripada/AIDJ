#include "FilterModels.h"

namespace spritz::dsp::filter
{
namespace
{
constexpr double smoothingSeconds = 0.004;
constexpr double flatQ = 0.70710678118654752;

/** Six octaves above a flat response at full resonance. */
double qFor (float resonance)               { return flatQ * std::exp2 (resonance * 0.061); }

double driveOf (const Values& v)            { return dbToGain (v[Parameter::drive]); }

/** Starts a tick for each value and notes whether any of them is on the move. */
struct TickStarter
{
    bool isMoving = false;

    void operator() (TickSmoother& s, double target)
    {
        s.beginTick (target);
        isMoving |= s.isMoving();
    }
};

/** Weights of the low, band and high-pass outputs for the morph type. */
struct MorphMix
{
    double low, band, high;

    explicit MorphMix (float percent)
    {
        const double position = percent * 0.02 - 1.0;               // -1 low, 0 band, 1 high
        low = std::max (0.0, -position);
        high = std::max (0.0, position);
        band = 1.0 - low - high;
    }
};
}

//==============================================================================
template <typename Action>
void StateVariableModel::forEachValue (const Values& v, Action&& apply)
{
    const auto type = v.choice<Type> (Parameter::type);
    const bool isSteep = v.isOn (Parameter::slope) && type != Type::peak;
    const double q = qFor (v[Parameter::resonance]);

    // Butterworth halves when steep. The resonant half comes first, so that changing the
    // slope only has to fade the second one in.
    const double firstK = 1.0 / (isSteep ? q * 1.30656296 / flatQ : q), secondK = 1.0 / 0.54119610;

    const auto applyMix = [&] (Section& s, double k, bool boosts)
    {
        double high = 0, band = 0, low = 0;

        switch (type)
        {
            case Type::lowPass:     low = 1; break;
            case Type::bandPass:    band = k; break;
            case Type::highPass:    high = 1; break;
            case Type::notch:       high = low = 1; break;

            case Type::peak:
                high = low = 1;
                band = k * (boosts ? dbToGain (v[Parameter::resonance] * 0.18f) : 1.0f);
                break;

            case Type::morph:
            {
                const MorphMix mix (v[Parameter::morph]);
                low = mix.low; band = mix.band * k; high = mix.high;
                break;
            }
        }

        apply (s.damping, k);
        apply (s.high, high);
        apply (s.band, band);
        apply (s.low, low);
    };

    applyMix (sections[0], firstK, true);
    applyMix (sections[1], secondK, false);
    apply (steepness, isSteep ? 1.0 : 0.0);

    // A resonance is held to about +12 dB. Below a Q of 8 it can't get there from full
    // scale, and the limit moves out of the way quickly.
    const double excess = 1.0 / (8.0 * firstK), room = excess < 1 ? excess * excess * excess * excess : 1.0;
    apply (limit, room / 4.0 + (driveOf (v) - 1.0) / 2.0);
}

void StateVariableModel::prepare (double rate, int samplesPerTick)
{
    inverseRate = 1.0 / rate;
    lastHz = 0;

    for (auto& s : sections)
        for (auto* value : { &s.damping, &s.high, &s.band, &s.low })
            value->prepare (rate, samplesPerTick, smoothingSeconds);

    steepness.prepare (rate, samplesPerTick, smoothingSeconds);
    limit.prepare (rate, samplesPerTick, smoothingSeconds);
}

void StateVariableModel::reset (const Values& v)
{
    forEachValue (v, [] (TickSmoother& s, double value) { s.snap (value); });

    for (auto& s : sections)
        s.s1 = s.s2 = {};
}

bool StateVariableModel::beginTick (const Values& v)
{
    TickStarter starter;
    forEachValue (v, starter);
    return starter.isMoving;
}

Double2 StateVariableModel::process (Double2 x, double hz)
{
    if (hz != lastHz)
    {
        lastHz = hz;
        g = fastTanPi (hz * inverseRate);
    }

    // One division gives both sections' feedback solutions.
    const double k1 = sections[0].damping.next(), k2 = sections[1].damping.next();
    const Double2 solutions = Double2 (1.0) / (Double2 (1.0) + Double2 (g) * (Double2 (g) + Double2 (k1, k2)));
    const std::array<double, 2> k { k1, k2 }, c1 { solutions.first(), solutions.second() };
    const double inverseLimit = limit.next(), steep = steepness.next();
    std::array<Double2, 2> y;

    for (std::size_t i = 0; i < 2; ++i)
    {
        auto& s = sections[i];
        const Double2 v3 = x - s.s2;
        const Double2 v1 = (s.s1 + v3 * g) * c1[i];
        const Double2 v2 = s.s2 + v1 * g;
        s.s1 = v1 * 2.0 - s.s1;
        s.s2 = v2 * 2.0 - s.s2;

        if (inverseLimit > 1.0e-5)
        {
            const Double2 over = s.s1 * inverseLimit;
            s.s1 = s.s1 / sqrt (Double2 (1.0) + over * over);
        }

        y[i] = (x - v1 * k[i] - v2) * s.high.next() + v1 * s.band.next() + v2 * s.low.next();
        x = y[i];
    }

    return y[0] + (y[1] - y[0]) * steep;
}

void StateVariableModel::process (Double2* audio, const double* hz, int numSamples)
{
    for (int i = 0; i < numSamples; ++i)
        audio[i] = process (audio[i], hz[i]);
}

//==============================================================================
template <typename Action>
void LadderModel::forEachValue (const Values& v, Action&& apply)
{
    // For each type, the shallow and the steep mix of the ladder's taps. With G for one
    // stage, a high-pass is (1 - G)^n, a band-pass (2G (1 - G))^(n/2), a notch the
    // sum of low and high, and the peak their difference.
    using Weights = std::array<double, 5>;
    constexpr Weights lowPass[] { { 0, 0, 1, 0, 0 }, { 0, 0, 0, 0, 1 } };
    constexpr Weights bandPass[] { { 0, 2, -2, 0, 0 }, { 0, 0, 4, -8, 4 } };
    constexpr Weights highPass[] { { 1, -2, 1, 0, 0 }, { 1, -4, 6, -4, 1 } };
    constexpr Weights notch[] { { 1, -2, 2, 0, 0 }, { 1, -4, 8, -8, 4 } };
    constexpr Weights peak { -1, 2, 0, 0, 0 };

    const std::size_t steep = v.isOn (Parameter::slope) ? 1 : 0;
    Weights chosen {};

    switch (v.choice<Type> (Parameter::type))
    {
        case Type::lowPass:     chosen = lowPass[steep]; break;
        case Type::bandPass:    chosen = bandPass[steep]; break;
        case Type::highPass:    chosen = highPass[steep]; break;
        case Type::notch:       chosen = notch[steep]; break;
        case Type::peak:        chosen = peak; break;

        case Type::morph:
        {
            const MorphMix mix (v[Parameter::morph]);

            for (std::size_t i = 0; i < 5; ++i)
                chosen[i] = mix.low * lowPass[steep][i] + mix.band * bandPass[steep][i] + mix.high * highPass[steep][i];
            break;
        }
    }

    for (std::size_t i = 0; i < 5; ++i)
        apply (weights[i], chosen[i]);

    const double k = v[Parameter::resonance] * 0.01 * StereoLadder::maxFeedback;
    apply (feedback, k);
    apply (inputGain, 1.0 + k * v[Parameter::bass] * 0.01);
    apply (outputGain, 1.0 / std::sqrt (driveOf (v)));
}

void LadderModel::prepare (double rate, int samplesPerTick)
{
    inverseRate = 1.0 / rate;
    lastHz = 0;

    for (auto& w : weights)
        w.prepare (rate, samplesPerTick, smoothingSeconds);

    for (auto* value : { &feedback, &inputGain, &outputGain })
        value->prepare (rate, samplesPerTick, smoothingSeconds);
}

void LadderModel::reset (const Values& v)
{
    forEachValue (v, [] (TickSmoother& s, double value) { s.snap (value); });
    ladder.reset();
}

bool LadderModel::beginTick (const Values& v)
{
    TickStarter starter;
    forEachValue (v, starter);
    return starter.isMoving;
}

Double2 LadderModel::process (Double2 x, double hz)
{
    if (hz != lastHz)
    {
        lastHz = hz;
        g = fastTanPi (hz * inverseRate);
    }

    const auto taps = ladder.process (x * inputGain.next(), g, feedback.next());
    Double2 y;

    for (std::size_t i = 0; i < 5; ++i)
        y += taps[i] * weights[i].next();

    return y * outputGain.next();
}

//==============================================================================
namespace
{
constexpr double combHeadroom = 10.0;
constexpr double lowestCombHz = 8.0;
}

template <typename Action>
void CombModel::forEachValue (const Values& v, Action&& apply)
{
    const bool isNegative = v.isOn (Parameter::polarity);
    const double r = v[Parameter::resonance] * 0.01;
    const double amount = std::min (0.995, 1.0 - (1.0 - r) * (1.0 - r));
    apply (feedback, isNegative ? -amount : amount);

    // Negative feedback repeats every second trip, so half the length keeps the pitch.
    apply (period, isNegative ? 0.5 : 1.0);

    // From 20 kHz down to 500 Hz.
    const double corner = std::min (0.45 * rate, 20000.0 * std::pow (0.025, v[Parameter::damping] * 0.01));
    const double a = onePoleCoefficient (1.0 / (twoPi * corner), rate), keep = 1.0 - a;
    apply (damping, a);

    // The low-pass delays the loop too, by this much at the pitch of the comb.
    const double w = twoPi * lastHz / rate;
    apply (loopDelay, std::atan2 (keep * std::sin (w), 1.0 - keep * std::cos (w)) / w);

    apply (outputGain, std::sqrt ((1.0 - amount * amount) / driveOf (v)));
}

void CombModel::prepare (double newRate, int samplesPerTick)
{
    rate = newRate;

    for (auto& line : lines)
        line.prepare ((int) std::ceil (rate / lowestCombHz) + 4);

    for (auto* value : { &feedback, &period, &damping, &loopDelay, &outputGain })
        value->prepare (rate, samplesPerTick, smoothingSeconds);
}

void CombModel::reset (const Values& v)
{
    lastHz = v[Parameter::cutoff];
    forEachValue (v, [] (TickSmoother& s, double value) { s.snap (value); });
    damped = {};

    for (auto& line : lines)
        line.reset();
}

bool CombModel::beginTick (const Values& v)
{
    forEachValue (v, TickStarter());
    return true;                                        // the low-pass's delay follows the cutoff
}

double CombModel::tailSeconds() const
{
    const double repeats = std::log (1.0e-5) / std::log (std::max (0.01, std::abs (feedback.value())));
    return std::min (30.0, repeats * period.value() / lastHz);
}

Double2 CombModel::process (Double2 x, double hz)
{
    lastHz = hz;

    // The line's newest entry is already one sample old.
    const double delay = std::max (1.0, rate / hz * period.next() - loopDelay.next() - 1.0);
    const Double2 echo { lines[0].read (delay), lines[1].read (delay) };
    damped += (echo - damped) * damping.next();
    const Double2 y = x + damped * feedback.next();
    const Double2 stored = fastTanh (y * (1.0 / combHeadroom)) * combHeadroom;
    lines[0].push ((float) stored.first());
    lines[1].push ((float) stored.second());
    return y * outputGain.next();
}

//==============================================================================
namespace
{
/** Average formants of men's voices, from Peterson and Barney's 1952 measurements. The
    levels are half of theirs in dB, so the upper two can be heard in a mix. */
struct Vowel
{
    std::array<double, 3> hz, db;
};

constexpr std::array<Vowel, 5> vowels
{{
    { { 730, 1090, 2440 }, { 0, -2, -13 } },
    { { 530, 1840, 2480 }, { 0, -7, -11 } },
    { { 270, 2290, 3010 }, { 0, -10, -12 } },
    { { 570, 840, 2410 }, { 0, -3, -17 } },
    { { 300, 870, 2240 }, { 0, -8, -20 } }
}};
}

template <typename Action>
void FormantModel::forEachValue (const Values& v, Action&& apply)
{
    const double position = v[Parameter::morph] * 0.01 * (vowels.size() - 1);
    const auto from = std::min ((std::size_t) position, vowels.size() - 2);
    const double t = position - (double) from;

    for (std::size_t i = 0; i < 3; ++i)
    {
        const auto& a = vowels[from];
        const auto& b = vowels[from + 1];
        apply (formants[i].octave, std::log2 (a.hz[i] / 1000.0) * (1 - t) + std::log2 (b.hz[i] / 1000.0) * t);
        apply (formants[i].gain, std::pow (10.0, 0.05 * (a.db[i] * (1 - t) + b.db[i] * t)));
    }

    apply (damping, 1.0 / (4.0 * std::exp2 (v[Parameter::resonance] * 0.035)));
    apply (outputGain, 1.0 / std::sqrt (driveOf (v)));
}

void FormantModel::prepare (double rate, int samplesPerTick)
{
    inverseRate = 1.0 / rate;

    for (auto& f : formants)
    {
        f.octave.prepare (rate, samplesPerTick, smoothingSeconds);
        f.gain.prepare (rate, samplesPerTick, smoothingSeconds);
    }

    for (auto* value : { &damping, &outputGain })
        value->prepare (rate, samplesPerTick, smoothingSeconds);
}

void FormantModel::reset (const Values& v)
{
    forEachValue (v, [] (TickSmoother& s, double value) { s.snap (value); });
    lastHz = 0;

    for (auto& f : formants)
    {
        f.ratio = std::exp2 (f.octave.value());
        f.section.reset();
    }
}

bool FormantModel::beginTick (const Values& v)
{
    TickStarter starter;
    forEachValue (v, starter);
    return starter.isMoving;
}

Double2 FormantModel::process (Double2 x, double hz)
{
    const double k = damping.next();
    const bool vowelMoves = formants[0].octave.isMoving() || formants[1].octave.isMoving();
    const bool isMoving = hz != lastHz || damping.isMoving() || vowelMoves;
    lastHz = hz;
    Double2 sum;

    for (auto& f : formants)
    {
        const double octave = f.octave.next();

        if (isMoving)
        {
            if (vowelMoves)
                f.ratio = fastExp2 (octave);

            const double g = fastTanPi (std::min (0.45, hz * f.ratio * inverseRate));
            f.coefficients = StereoSection::Coefficients::fromSvf (g, k, 0, k, 0);
        }

        sum += f.section.process (x, f.coefficients) * f.gain.next();
    }

    return sum * outputGain.next();
}
}
