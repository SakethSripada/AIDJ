#pragma once

#include "critic/measure/Heard.h"

namespace spritz::critic
{
/** How well the notes of the two tracks go together where both are heard. */
struct Harmony
{
    /** 0 if both use the same notes equally often, 0.5 if there is no relation, 1 if each uses those that the
        other leaves out. Two tracks in keys that fit reach 0.24, one in twenty of them more than 0.45. A
        semitone apart it is 0.65. */
    double strangeness = 0;
    int bars = 0;                               // that it was measured in; 0 if notes never meet
    int first = 0, last = 0;                    // the bars of the scene from which to which that is
};

Harmony measureHarmony (const Heard&);
}
