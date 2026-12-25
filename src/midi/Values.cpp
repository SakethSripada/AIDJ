#include "Values.h"
#include <algorithm>
#include <array>
#include <utility>

namespace spritz::midi
{
float positionOf (int value, int most, bool hasMiddle)
{
    constexpr float end = 0.01f;
    const int middle = (most + 1) / 2;
    const auto v = std::clamp (value, 0, most);

    const float position = ! hasMiddle ? (float) v / (float) most
                         : v <= middle ? 0.5f * (float) v / (float) middle
                                       : 0.5f + 0.5f * (float) (v - middle) / (float) (most - middle);

    return position <= end ? 0.0f : position >= 1 - end ? 1.0f : position;
}

int stepsOf (int value, Encoding encoding)
{
    switch (encoding)
    {
        case Encoding::twosComplement:  return value < 64 ? value : value - 128;
        case Encoding::offset64:        return value - 64;
        case Encoding::signBit:         return value < 64 ? value : 64 - value;
        case Encoding::onesComplement:  return value < 64 ? value : value - 127;
        case Encoding::onOff:           return value < 64 ? -1 : 1;
    }
    return 0;
}

namespace
{
constexpr std::array<std::pair<std::string_view, Encoding>, 5> encodings
{{
    { "twosComplement", Encoding::twosComplement }, { "offset64", Encoding::offset64 }, { "signBit", Encoding::signBit },
    { "onesComplement", Encoding::onesComplement }, { "onOff", Encoding::onOff }
}};
}

std::string_view nameOf (Encoding e)
{
    return encodings[(std::size_t) e].first;
}

std::optional<Encoding> findEncoding (std::string_view name)
{
    for (auto& [text, encoding] : encodings)
        if (text == name)
            return encoding;

    return {};
}

std::optional<int> HighAndLow::hear (int value, Part part, double now)
{
    // Which half a device sends first never changes. Knowing it, a lone second half needn't wait, and a lost
    // message can't make all the later ones pair up with the wrong neighbor. It can only be told after a pause.
    const bool startsAnew = now - last > 0.02;
    last = now;
    (part == Part::high ? upper : lower) = value;

    if (waitsFor == part && now - since < patience)
    {
        if (isFirstPair) comesFirst = part == Part::high ? Part::low : Part::high;
        waitsFor = Part::none;
        isFirstPair = false;
        return whole();
    }

    if (! startsAnew && comesFirst != Part::none && comesFirst != part)
    {
        waitsFor = Part::none;
        return whole();
    }

    waitsFor = part == Part::high ? Part::low : Part::high;
    isFirstPair = startsAnew;
    since = now;
    return {};
}

std::optional<int> HighAndLow::tick (double now)
{
    if (waitsFor == Part::none || now - since < patience) return {};
    waitsFor = Part::none;
    return whole();
}
}
