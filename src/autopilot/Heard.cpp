#include "autopilot/Heard.h"
#include "dsp/core/Numbers.h"
#include <algorithm>

namespace aidj::autopilot
{
namespace
{
constexpr std::int64_t night = 8 * 3600;
constexpr int longestNight = 400;                   // tracks

/** "Artist - Title" without "(Extended Mix)" and the like, or nothing if there is no title. */
std::string songOf (const Track& t)
{
    if (t.title.empty()) return {};
    const auto bracket = t.title.find_first_of ("([", 1);
    return dsp::lowerCase (t.artist) + '\n' + dsp::lowerCase (dsp::trimmed (std::string_view (t.title).substr (0, bracket)));
}

template <class Map, class Name>
int agoIn (const Map& map, const Name& name, int total)
{
    const auto found = map.find (name);
    return found == map.end() ? 0 : total - found->second + 1;
}
}

Heard::Heard (const plan::SetPlan& plan, const library::Library& library, const TrackSource& source, std::int64_t now)
{
    auto past = library.history (longestNight);
    std::erase_if (past, [&] (auto& p)
    {
        const bool isPlanned = std::any_of (plan.items.begin(), plan.items.end(), [&] (auto& i) { return i.track == p.track; });
        return isPlanned || p.at > now || now - p.at > night;
    });

    std::stable_sort (past.begin(), past.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    for (auto& p : past) if (const auto track = source.find (p.track)) add (*track);

    for (auto& item : plan.items)
    {
        if (const auto track = source.find (item.track)) add (*track);
        if (const auto* mix = plan.mixInto (item.id)) manners.push_back (mix->style);
    }
}

void Heard::add (const Track& t)
{
    tracks[t.id] = ++total;
    if (! t.artist.empty()) artists[dsp::lowerCase (t.artist)] = total;
    if (auto song = songOf (t); ! song.empty()) songs[std::move (song)] = total;
    if (t.analysis != nullptr) levels.push_back (t.analysis->energy);
}

int Heard::track (TrackId id) const         { return agoIn (tracks, id, total); }
int Heard::artist (const Track& t) const    { return t.artist.empty() ? 0 : agoIn (artists, dsp::lowerCase (t.artist), total); }
int Heard::song (const Track& t) const      { return t.title.empty() ? 0 : agoIn (songs, songOf (t), total); }
}
