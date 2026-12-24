#include "XmlReader.h"
#include "base/Text.h"
#include "library/Files.h"
#include "library/Folding.h"
#include "library/Library.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>

namespace aidj::library
{
namespace
{
namespace fs = std::filesystem;

bool isAbsolute (std::string_view path)
{
    return path.starts_with ('/') || (path.size() > 2 && std::isalpha ((unsigned char) path[0]) && path[1] == ':' && path[2] == '/');
}

/** Playlists come from every system: with backslashes, as addresses, or relative to where they are. The first way
    to read a line that leads to a file is right. */
std::string findFile (const std::string& line, const fs::path& folder)
{
    const auto resolved = [&] (std::string path)
    {
        return isAbsolute (path) ? path : fromPath ((folder / toPath (path)).lexically_normal());
    };

    auto slashes = pathFromUrl (line);
    std::replace (slashes.begin(), slashes.end(), '\\', '/');
    for (const auto& way : { line, slashes, percentDecoded (slashes) }) if (const auto path = resolved (way); fileExists (path)) return path;
    return resolved (slashes);
}

std::string withoutMark (std::string text)      { return text.starts_with ("\xef\xbb\xbf") ? text.substr (3) : text; }

std::string onOneLine (std::string text)
{
    for (auto& c : text) if ((unsigned char) c < 0x20) c = ' ';
    return text;
}
}

ImportReport importPlaylist (Library& library, const std::string& file)
{
    std::ifstream stream (toPath (file), std::ios::binary);
    if (! stream) return { 0, 0, 0, 0, { quoteText (file) + " can't be read." } };
    auto content = withoutMark (std::string (std::istreambuf_iterator<char> (stream), {}));
    if (! isUtf8 (content)) content = fromLatin1 (content);

    Collection collection;
    collection.lists.push_back ({ {}, fileStem (file), {} });
    const auto folder = fs::absolute (toPath (file)).parent_path();
    Track hint;

    for (std::string_view rest = content; ! rest.empty();)
    {
        const auto end = std::min (rest.find_first_of ("\r\n"), rest.size());
        std::string line (rest.substr (0, end));
        rest.remove_prefix (std::min (end + 1, rest.size()));
        while (line.ends_with (' ')) line.pop_back();
        if (line.empty()) continue;

        if (line.starts_with ("#EXTINF:"))
        {
            // #EXTINF:seconds,Artist - Title
            const auto comma = line.find (',');
            hint = {};
            hint.seconds = std::max (0.0, toReal (line.substr (8, comma == std::string::npos ? comma : comma - 8)));
            if (comma == std::string::npos) continue;
            const auto words = line.substr (comma + 1);
            const auto dash = words.find (" - ");
            hint.title = dash == std::string::npos ? words : words.substr (dash + 3);
            if (dash != std::string::npos) hint.artist = words.substr (0, dash);
            continue;
        }
        if (line.starts_with ('#')) continue;

        hint.path = findFile (line, folder);
        collection.lists[0].tracks.push_back ((int) collection.tracks.size());
        collection.tracks.push_back (std::exchange (hint, {}));
    }

    if (collection.tracks.empty()) return { 0, 0, 0, 0, { quoteText (file) + " has no tracks in it." } };
    return library.merge (collection);
}

Status exportPlaylist (const Library& library, CrateId crate, const std::string& file)
{
    const auto all = library.crates();
    if (std::none_of (all.begin(), all.end(), [&] (auto& c) { return c.id == crate; })) return Error { "There is no crate c" + std::to_string (crate) + "." };

    std::ofstream stream (toPath (file), std::ios::binary | std::ios::trunc);
    stream << "#EXTM3U\n";
    for (auto& track : library.tracksIn (crate))
        stream << "#EXTINF:" << std::lround (track->seconds) << ',' << onOneLine (track->artist.empty() ? track->title : track->artist + " - " + track->title)
               << '\n' << track->path << '\n';
    stream.flush();
    if (! stream) return Error { quoteText (file) + " can't be written." };
    return Ok();
}
}
