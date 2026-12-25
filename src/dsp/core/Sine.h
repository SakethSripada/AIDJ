#pragma once

#include <cmath>

namespace spritz::dsp
{
/** The sine of a phase in turns, for any phase from -2^51 to 2^51. Accurate to 2e-11, and
    several times faster than std::sin. */
inline double sineOfTurns (double turns)
{
    turns -= std::floor (turns + 0.5);

    // Reflect the outer quarters onto the inner ones, where the polynomial holds.
    if (turns > 0.25)
        turns = 0.5 - turns;
    else if (turns < -0.25)
        turns = -0.5 - turns;

    const double u = 4.0 * turns, u2 = u * u;
    return u * (1.5707963266218743 + u2 * (-0.645964092652681 + u2 * (0.0796925873349261
             + u2 * (-0.004681620350521911 + u2 * (0.00016021724603686697 - u2 * 3.4182129298093717e-06)))));
}
}
