#include "autopilot/Heard.h"
#include "dsp/core/Numbers.h"
#include <algorithm>

namespace aidj::autopilot
{
namespace
{
constexpr std::int64_t night = 8 * 3600;
constexpr int longestNight = 400;                   // tracks

template <class Map, class Name>
int agoIn (const Map& map, const Name& name, int total)
{
    const auto found = map.find (name);
    return found == map.end() ? 0 : total - found->second + 1;
}
}

std::string songOf (const Track& t)
{
    auto title = dsp::lowerCase (t.title);
    title = std::string (dsp::trimmed (std::string_view (title).substr (0, title.find_first_of ("([", 1))));

    // Files without tags are called by their names, such as song-instrumental.
    for (const std::string_view version : { "instrumental", "acapella", "a cappella", "extended mix", "original mix", "extended", "radio edit", "club mix", "dub mix", "clean", "dirty" })
        if (title.ends_with (version))
        {
            const auto before = title.find_last_not_of (" -_", title.size() - version.size() - 1);
            if (title.size() == version.size() || before == std::string::npos || before + 1 + version.size() == title.size()) continue;
            title.resize (before + 1);
            break;
        }

    return title.empty() ? title : dsp::lowerCase (t.artist) + '\n' + title;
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
