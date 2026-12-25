#include "music/TrackAnalysis.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace spritz
{
namespace
{
constexpr std::array<std::string_view, 6> sectionNames { "intro", "verse", "build", "drop", "breakdown", "outro" };
}

std::string_view nameOf (Section::Kind kind)    { return sectionNames[(std::size_t) kind]; }

std::optional<Section::Kind> sectionKind (std::string_view name)
{
    for (std::size_t i = 0; i < sectionNames.size(); ++i)
        if (sectionNames[i] == name)
            return (Section::Kind) i;

    return std::nullopt;
}

float matchingGain (const TrackAnalysis& a)
{
    constexpr float shared = -14, mostBoost = 9, mostCut = 15, highestPeak = 3;
    const float wanted = std::min ({ shared - a.loudness, highestPeak - a.truePeak, mostBoost });
    return std::pow (10.0f, std::max (-mostCut, wanted) * 0.05f);
}
}
