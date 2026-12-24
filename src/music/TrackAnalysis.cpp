#include "music/TrackAnalysis.h"
#include <array>

namespace aidj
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
}
