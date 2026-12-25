#pragma once

#include "dsp/devices/CommonParameters.h"

namespace spritz::dsp
{
struct TransientParameters
{
    enum Index { attack, sustain, speed, focus, split, lookahead, clip, mix, output, bypass, count };

    enum Focus { everything, lows, highs };

    static constexpr std::string_view focuses[] { "Everything", "Lows", "Highs" };
    static constexpr std::string_view lookaheads[] { "Off", "1 ms" };

    static constexpr ParameterInfo table[]
    {
        { "attackAmount", "Attack", -100, 100, 0, Unit::percent, Scale::linear, {},
          "Up makes the start of each hit stand out, down softens it. It works the same on quiet and loud hits." },
        { "sustainAmount", "Sustain", -100, 100, 0, Unit::percent, Scale::linear, {},
          "Up lets each hit ring longer and brings out the room, down makes it short and dry." },
        { "speed", "Speed", 0.25f, 4, 1, Unit::none, Scale::logarithmic, {},
          "Higher suits short, fast hits. Lower takes in longer attacks such as strings or bass." },
        common::choice ("focus", "Focus", focuses, everything,
                        "Which part of the sound is shaped. The rest passes unchanged, so a snare can snap without its body moving."),
        { "split", "Split", 40, 10000, 250, Unit::hertz, Scale::logarithmic, {},
          "Where Lows end and Highs begin." },
        common::choice ("lookahead", "Lookahead", lookaheads, 0,
                        "Delays the sound a little so that even the very first moment of a hit is shaped.", false),
        common::toggle ("softClip", "Soft Clip", false,
                        "Rounds off peaks that would pass full scale, so that boosted hits get denser instead of louder."),
        common::mix,
        common::output,
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
