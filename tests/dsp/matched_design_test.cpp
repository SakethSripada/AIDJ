#include "dsp/filter/MatchedDesign.h"
#include <catch2/catch_test_macros.hpp>
#include <functional>

using namespace spritz::dsp;

namespace
{
struct Error
{
    double worst = 0, hz = 0, q = 0, db = 0;
};

using Shape = std::function<AnalogSection (double db, double q)>;

/** The largest difference in dB from the analog curve up to 20 kHz, where that is above -60 dB. */
Error worstError (const Shape& shape, double rate, double highestQ, bool hasGain)
{
    Error error;

    for (double hz = 20; hz <= 20000; hz *= 1.07)
        for (double q = 0.3; q <= highestQ; q *= 1.3)
            for (double db : { -24.0, -12.0, -5.0, -1.0, 1.0, 5.0, 12.0, 24.0 })
            {
                if (! hasGain && db > -24)
                    break;

                const auto analog = shape (db, q);
                const auto digital = designMatched (analog, twoPi * hz / rate);

                for (double f = 20; f <= 20001; f *= 1.0594631)
                {
                    const double wanted = 10 * std::log10 (std::max (1.0e-12, analog.magnitudeSquared (f / hz)));

                    if (wanted < -60)
                        continue;

                    const double e = std::abs (wanted - 10 * std::log10 (digital.magnitudeSquared (twoPi * f / rate)));

                    if (! (e <= error.worst))
                        error = { e, hz, q, db };
                }
            }

    return error;
}
}

TEST_CASE ("matched filters follow the analog curve up to 20 kHz", "[dsp][filter]")
{
    const auto check = [] (const char* name, const Shape& shape, double rate, double highestQ, bool hasGain, double limit)
    {
        const auto e = worstError (shape, rate, highestQ, hasGain);
        INFO (name << " at " << rate << ": " << e.worst << " dB off for " << e.hz << " Hz, Q " << e.q << ", " << e.db << " dB");
        CHECK (e.worst < limit);
    };

    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        check ("bell", AnalogSection::bell, rate, 8, true, 0.1);
        check ("low shelf", AnalogSection::lowShelf, rate, 8, true, 0.1);
        check ("high shelf", AnalogSection::highShelf, rate, 8, true, 0.1);
        check ("tilt", AnalogSection::tilt, rate, 8, true, 0.1);
        check ("low pass", [] (double, double q) { return AnalogSection::lowPass (q); }, rate, 8, false, 0.1);
        check ("high pass", [] (double, double q) { return AnalogSection::highPass (q); }, rate, 8, false, 0.1);
        check ("band pass", [] (double, double q) { return AnalogSection::bandPass (q); }, rate, 8, false, 0.1);
        check ("notch", [] (double, double q) { return AnalogSection::notch (q); }, rate, 8, false, 0.1);
        check ("one-pole low pass", [] (double, double) { return AnalogSection::onePoleLowPass(); }, rate, 0.3, false, 0.1);
        check ("one-pole high pass", [] (double, double) { return AnalogSection::onePoleHighPass(); }, rate, 0.3, false, 0.1);
    }
}

TEST_CASE ("matched filters stay stable at every setting", "[dsp][filter]")
{
    for (double rate : { 44100.0, 192000.0 })
        for (double hz = 10; hz < 0.49 * rate; hz *= 1.1)
            for (double q = 0.1; q <= 40; q *= 1.5)
                for (double db = -30; db <= 30; db += 7.5)
                    for (const auto& analog : { AnalogSection::bell (db, q), AnalogSection::highShelf (db, q), AnalogSection::lowPass (q) })
                    {
                        const auto design = designMatched (analog, twoPi * hz / rate);

                        for (const auto& section : { design.main, design.correction })
                        {
                            const auto& d = section.denominator;
                            INFO (hz << " Hz, Q " << q << ", " << db << " dB");
                            REQUIRE (d.dc > 0);
                            REQUIRE (d.nyquist > 0);
                            REQUIRE (d.difference > 0);
                            REQUIRE (std::isfinite (section.coefficients().direct));
                        }
                    }
}
