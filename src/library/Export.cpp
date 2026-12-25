#include "Files.h"
#include "Library.h"
#include "base/Text.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>

/** Lists of tracks as files that other programs and people can read. */
namespace spritz::library
{
namespace
{
std::string onOneLine (std::string text)
{
    for (auto& c : text) if ((unsigned char) c < 0x20) c = ' ';
    return text;
}

std::string nameOf (const std::string& artist, const std::string& title)
{
    return onOneLine (artist.empty() ? title : artist + " - " + title);
}

std::string clockText (std::int64_t seconds)
{
    char text[40] {};
    std::snprintf (text, sizeof text, "%lld:%02d:%02d", (long long) (seconds / 3600), (int) (seconds / 60 % 60), (int) (seconds % 60));
    return text;
}

std::string playlistOf (const std::vector<TrackRef>& tracks)
{
    std::string text = "#EXTM3U\n";
    for (auto& track : tracks)
        text += "#EXTINF:" + std::to_string (std::llround (track->seconds)) + "," + nameOf (track->artist, track->title) + "\n" + track->path + "\n";
    return text;
}

Status save (const std::string& text, const std::string& file)
{
    std::ofstream stream (toPath (file), std::ios::binary | std::ios::trunc);
    stream << text;
    stream.flush();
    if (! stream) return Error { quoteText (file) + " can't be written." };
    return Ok();
}
}

Status exportPlaylist (const Library& library, CrateId crate, const std::string& file)
{
    const auto all = library.crates();
    if (std::none_of (all.begin(), all.end(), [&] (auto& c) { return c.id == crate; })) return Error { "There is no crate c" + std::to_string (crate) + "." };
    return save (playlistOf (library.tracksIn (crate)), file);
}

Status exportPlaylist (const Library& library, const std::vector<TrackId>& ids, const std::string& file)
{
    std::vector<TrackRef> tracks;
    for (const auto id : ids) if (auto track = library.find (id)) tracks.push_back (std::move (track));
    if (tracks.empty()) return Error { "There is nothing in this list to write down." };
    return save (playlistOf (tracks), file);
}

Status exportHistory (const Library& library, const std::string& set, const std::string& file)
{
    auto plays = library.history (0);
    std::erase_if (plays, [&] (auto& p) { return p.set != set; });
    if (plays.empty()) return Error { "Nothing was played in a set named " + quoteText (set) + "." };
    std::reverse (plays.begin(), plays.end());          // the history has the latest first

    auto kind = fromPath (toPath (file).extension());
    for (auto& c : kind) c = (char) std::tolower ((unsigned char) c);
    if (kind == ".m3u8" || kind == ".m3u")
    {
        std::vector<TrackRef> tracks;                   // those that aren't in the library any more have no file to list
        for (auto& p : plays) if (auto track = library.find (p.track)) tracks.push_back (std::move (track));
        return save (playlistOf (tracks), file);
    }

    auto text = onOneLine (set) + "\n\n";
    for (auto& p : plays) text += clockText (p.at - plays.front().at) + "  " + nameOf (p.artist, p.title) + "\n";
    return save (text, file);
}
}
