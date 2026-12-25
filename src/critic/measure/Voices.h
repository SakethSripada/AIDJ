#pragma once

#include "critic/measure/Heard.h"

namespace spritz::critic
{
/** Who sings when, and how loud it comes out. In quarters of a beat from the start of the scene. What is sung is
    known for a bar beyond the ends of a track too, to tell whether it was cut off in the middle of a line. */
struct Voices
{
    static constexpr int cellsPerBeat = 4;

    struct Side
    {
        std::vector<double> sung;               // of the recording, mean square; 0 between words
        std::vector<double> gain;               // what faders, bands and filters leave of a voice
        bool isCertain = false;                 // from the separated voice. Otherwise only lines are known, not words

        double heard (std::size_t cell) const   { return sung[cell] * gain[cell] * gain[cell]; }
    };

    Side out, in;

    int cells() const                           { return (int) out.sung.size(); }
};

Voices measureVoices (const Heard&);
}
