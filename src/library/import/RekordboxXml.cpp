#include "RekordboxXml.h"
#include "ImportedGrid.h"
#include "XmlReader.h"
#include "base/Text.h"
#include "library/Files.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <unordered_map>

namespace spritz::library
{
namespace
{
struct Mark { double seconds = 0, end = 0; int type = 0, number = -1; std::uint32_t color = 0; std::string name; };
struct Tempo { double seconds = 0, bpm = 0; int beatsPerBar = 4, beatInBar = 1; };

/** Unix seconds from yyyy-mm-dd. */
std::int64_t dateFrom (std::string_view text)
{
    if (text.size() < 10) return 0;
    const std::chrono::year_month_day date { std::chrono::year (toInt (text.substr (0, 4))), std::chrono::month ((unsigned) toInt (text.substr (5, 2))),
                                             std::chrono::day ((unsigned) toInt (text.substr (8, 2))) };
    if (! date.ok()) return 0;
    return std::chrono::sys_seconds (std::chrono::sys_days (date)).time_since_epoch().count();
}

/** With "Add My Tag to the comments", rekordbox writes: some words of the user, then "/" "* Peak / Vocal *" "/". */
void takeTagsOutOf (std::string& comment, std::vector<std::string>& tags)
{
    const auto start = comment.find ("/*"), end = comment.find ("*/", start == std::string::npos ? 0 : start);
    if (start == std::string::npos || end == std::string::npos) return;

    std::string_view list (comment.data() + start + 2, end - start - 2);
    const auto trimmed = [] (std::string_view s)
    {
        while (s.starts_with (' ')) s.remove_prefix (1);
        while (s.ends_with (' ')) s.remove_suffix (1);
        return std::string (s);
    };
    while (! list.empty())
    {
        const auto slash = std::min (list.find (" / "), list.size());
        if (auto tag = trimmed (list.substr (0, slash)); ! tag.empty()) tags.push_back (std::move (tag));
        list.remove_prefix (std::min (slash + 3, list.size()));
    }
    comment.erase (start, end + 2 - start);
    comment = trimmed (comment);
}

BeatGrid gridFrom (std::vector<Tempo> tempos)
{
    std::erase_if (tempos, [] (auto& t) { return t.bpm < 20 || t.bpm > 999; });
    if (tempos.empty()) return {};
    std::stable_sort (tempos.begin(), tempos.end(), [] (auto& a, auto& b) { return a.seconds < b.seconds; });

    const auto beatsPerBar = tempos.front().beatsPerBar;
    std::vector<BeatGrid::Anchor> marks { { (double) (tempos.front().beatInBar - 1), tempos.front().seconds } };
    auto bpm = tempos.front().bpm;

    for (auto& t : tempos)
    {
        // A mark is always on a beat, whatever is left over is rounding in the file.
        const auto beats = std::round ((t.seconds - marks.back().seconds) * bpm / 60);
        if (beats >= 1) marks.push_back ({ marks.back().beat + beats, t.seconds });
        bpm = t.bpm;
    }
    marks.push_back ({ marks.back().beat + 64, marks.back().seconds + 64 * 60 / bpm });
    return gridFromMarks (std::move (marks), beatsPerBar);
}

/** Hot cues keep their letters. The first memory cue is where the track starts, and the others go behind the
    first eight letters, except those that only repeat a hot cue, which is how many people work. */
std::vector<Cue> cuesFrom (std::vector<Mark> marks)
{
    enum { cuePoint = 0, load = 3, loop = 4 };
    std::erase_if (marks, [] (auto& m) { return (m.type != cuePoint && m.type != load && m.type != loop) || m.seconds < 0; });
    std::stable_sort (marks.begin(), marks.end(), [] (auto& a, auto& b) { return a.seconds < b.seconds; });

    std::vector<Cue> cues;
    const auto add = [&] (int slot, const Mark& m)
    {
        const auto length = m.type == loop ? std::max (0.0, m.end - m.seconds) : 0.0;
        cues.push_back ({ slot, m.seconds, length, m.name, m.color });
    };
    const auto isSlotTaken = [&] (int slot) { return std::any_of (cues.begin(), cues.end(), [&] (auto& c) { return c.slot == slot; }); };

    for (auto& m : marks) if (m.number >= 0 && ! isSlotTaken (m.number)) add (m.number, m);
    const auto isHotCue = [hotCues = cues] (const Mark& m)
    {
        return std::any_of (hotCues.begin(), hotCues.end(), [&] (auto& c) { return std::abs (c.seconds - m.seconds) < 0.0015 && (c.loopSeconds > 0) == (m.type == loop); });
    };

    for (int next = 8; auto& m : marks)
    {
        if (m.number >= 0) continue;
        if (! isSlotTaken (Cue::mainCue) && m.type != loop) cues.push_back ({ Cue::mainCue, m.seconds, 0, {}, 0 });
        if (m.type == load || isHotCue (m)) continue;
        while (isSlotTaken (next)) ++next;
        add (next, m);
    }

    std::stable_sort (cues.begin(), cues.end(), [] (auto& a, auto& b) { return a.slot < b.slot; });
    return cues;
}

class Handler final : public XmlHandler
{
public:
    Collection collection;
    bool isRekordbox = false;

    void start (std::string_view element, const Attributes& given) override
    {
        if (element == "DJ_PLAYLISTS")          isRekordbox = true;
        else if (element == "COLLECTION")       isInCollection = true;
        else if (element == "NODE")             startNode (given);
        else if (element == "TRACK")            isInCollection ? startTrack (given) : listTrack (given);
        else if (element == "TEMPO")            tempos.push_back ({ given.real ("Inizio"), given.real ("Bpm"), beatsPerBar (given ("Metro")), std::max (1, given.integer ("Battito", 1)) });
        else if (element == "POSITION_MARK")    marks.push_back ({ given.real ("Start"), given.real ("End"), given.integer ("Type"), given.integer ("Num", -1),
                                                                   (std::uint32_t) ((given.integer ("Red") & 255) << 16 | (given.integer ("Green") & 255) << 8 | (given.integer ("Blue") & 255)),
                                                                   std::string (given ("Name")) });
    }

    void end (std::string_view element) override
    {
        if (element == "COLLECTION")                            isInCollection = false;
        else if (element == "TRACK" && isInCollection)          endTrack();
        else if (element == "NODE" && ! nodes.empty())
        {
            if (nodes.back().list >= 0) isInList = false;
            nodes.pop_back();
        }
    }

private:
    struct Node { std::string name; int list = -1; };

    static int beatsPerBar (std::string_view metro)
    {
        const auto beats = toInt (metro.substr (0, metro.find ('/')));
        return beats >= 2 && beats <= 16 ? beats : 4;
    }

    void startTrack (const Attributes& given)
    {
        track = {};
        marks.clear();
        tempos.clear();
        number = std::string (given ("TrackID"));
        location = std::string (given ("Location"));

        track.path = pathFromUrl (location);
        track.title = given ("Name");
        if (const auto mix = given ("Mix"); ! mix.empty() && track.title.find (mix) == std::string::npos) track.title += " (" + std::string (mix) + ")";
        track.artist = given ("Artist");
        track.album = given ("Album");
        track.genre = given ("Genre");
        track.comment = given ("Comments");
        track.label = given ("Label");
        track.fileKey = given ("Tonality");
        track.year = std::clamp (given.integer ("Year"), 0, 9999);
        track.rating = std::clamp ((given.integer ("Rating") + 25) / 51, 0, 5);
        track.seconds = given.real ("TotalTime");
        track.fileBpm = given.real ("AverageBpm");
        track.playCount = std::max (0, given.integer ("PlayCount"));
        track.addedAt = dateFrom (given ("DateAdded"));
        if (const auto color = given ("Colour"); color.starts_with ("0x")) track.color = (std::uint32_t) std::strtoul (std::string (color).c_str(), nullptr, 16) & 0xffffff;
        takeTagsOutOf (track.comment, track.tags);
    }

    void endTrack()
    {
        if (track.path.empty()) { if (collection.problems.size() < 20) collection.problems.push_back (quoteText (track.title) + " has no file"); return; }
        track.fileGrid = gridFrom (std::move (tempos));
        track.cues = cuesFrom (std::move (marks));
        tempos = {};
        marks = {};

        const auto index = (int) collection.tracks.size();
        byNumber.emplace (number, index);
        byLocation.emplace (location, index);
        collection.tracks.push_back (std::move (track));
    }

    void startNode (const Attributes& given)
    {
        Node node { std::string (given ("Name")) };
        if (given ("Type") == "1")
        {
            Collection::List list;
            // The outermost is called ROOT and isn't one of the user's.
            for (std::size_t i = 1; i < nodes.size(); ++i) list.folders.push_back (nodes[i].name);
            list.name = node.name;
            node.list = (int) collection.lists.size();
            collection.lists.push_back (std::move (list));
            usesLocations = given ("KeyType") == "1";
            isInList = true;
        }
        nodes.push_back (std::move (node));
    }

    void listTrack (const Attributes& given)
    {
        if (! isInList || nodes.empty() || nodes.back().list < 0) return;
        const auto& known = usesLocations ? byLocation : byNumber;
        if (const auto found = known.find (std::string (given ("Key"))); found != known.end())
            collection.lists[(std::size_t) nodes.back().list].tracks.push_back (found->second);
    }

    Track track;
    std::string number, location;
    std::vector<Mark> marks;
    std::vector<Tempo> tempos;
    std::unordered_map<std::string, int> byNumber, byLocation;
    std::vector<Node> nodes;
    bool isInCollection = false, isInList = false, usesLocations = false;
};
}

Result<Collection> readRekordboxXml (const std::string& file, const std::function<bool (double)>& keepGoing)
{
    Handler handler;
    handler.collection.source = "rekordbox";
    auto wasStopped = false;
    const auto done = readXml (file, handler, [&] (double part) { wasStopped = keepGoing && ! keepGoing (part); return ! wasStopped; });

    if (wasStopped) return Error { "Reading was stopped." };
    if (! done && handler.collection.tracks.empty()) return done.error();
    if (! handler.isRekordbox) return Error { quoteText (file) + " isn't a collection from rekordbox. There, choose File > Export Collection in xml format." };
    if (! done) handler.collection.problems.push_back (done.error().message + " What came before was read.");
    return std::move (handler.collection);
}

ImportReport importRekordboxXml (Library& library, const std::string& file, const std::function<bool (double)>& keepGoing)
{
    const auto part = [&] (double from, double size) { return [&keepGoing, from, size] (double done) { return ! keepGoing || keepGoing (from + size * done); }; };
    const auto collection = readRekordboxXml (file, part (0, 0.4));
    if (! collection) return { 0, 0, 0, 0, { collection.error().message } };
    return library.merge (*collection, part (0.4, 0.6));
}
}
