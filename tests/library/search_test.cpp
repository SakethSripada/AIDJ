#include "LibraryTestTools.h"
#include "library/Filter.h"
#include "library/Folding.h"

using namespace spritz;
using namespace spritz::library;
using namespace spritz::library::tests;

namespace
{
std::int64_t now()                              { return std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now().time_since_epoch()).count(); }

/** Seven tracks that differ in all that can be asked for. */
struct Shelf
{
    TemporaryFolder folder;
    std::shared_ptr<Library> library = openLibrary (folder / "library.db");
    std::vector<TrackId> ids;

    Shelf()
    {
        auto rooms = track ("Mira Voss", "Rooms", 127, "8A", 8);
        rooms.genre = "Deep House";
        rooms.year = 2019;
        rooms.rating = 5;
        rooms.addedAt = now() - 10 * 86400;

        auto undertow = track ("Sable", "Undertow (Extended Mix)", 125, "4A", 8.4f);
        undertow.genre = "House";
        undertow.year = 2015;
        undertow.addedAt = now() - 100 * 86400;

        auto halcyon = track ("Oru", "Halcyon", 126.4, "9A", 7);
        halcyon.genre = "Techno";
        halcyon.tags = { "peak time" };
        halcyon.rating = 3;
        halcyon.playCount = 4;
        halcyon.lastPlayedAt = now() - 3 * 86400;
        halcyon.addedAt = now() - 400 * 86400;

        auto cafe = track ("Beyonc\xc3\xa9", "Caf\xc3\xa9 d'Or", 63.5, "8B", 3);
        auto withVocals = std::make_shared<TrackAnalysis> (*cafe.analysis);
        withVocals->vocals = { { 0, 300 } };
        cafe.analysis = withVocals;

        auto dont = track ("AC/DC", "Don\xe2\x80\x99t Stop", 0);
        dont.fileBpm = 174;
        dont.fileKey = "Am";
        dont.comment = "key=value stuff";
        dont.seconds = 215;

        ids = put (*library, { rooms, undertow, halcyon, cafe, dont });
    }

    Titles find (const std::string& text) const { return titles (library->search ({ text, {}, {}, SortBy::added, true, 0, 0 })); }
    int count (const std::string& text) const   { return library->search ({ text }).total; }
};

const std::string rooms = "Rooms", undertow = "Undertow (Extended Mix)", halcyon = "Halcyon", cafe = "Caf\xc3\xa9 d'Or", dont = "Don\xe2\x80\x99t Stop";
}

TEST_CASE ("Words are found in any field, however they are written")
{
    Shelf shelf;
    CHECK (shelf.find ("rooms") == Titles { rooms });
    CHECK (shelf.find ("ROO voss") == Titles { rooms });
    CHECK (shelf.find ("beyonce cafe") == Titles { cafe });
    CHECK (shelf.find ("dont") == Titles { dont });
    CHECK (shelf.find ("don't stop") == Titles { dont });
    CHECK (shelf.find ("\"extended mix\"") == Titles { undertow });
    CHECK (shelf.find ("\"mix extended\"").empty());
    CHECK (shelf.find ("ac/dc") == Titles { dont });
    CHECK (shelf.find ("house -deep") == Titles { undertow });
    CHECK (shelf.count ("") == 5);
    CHECK (shelf.count ("   ") == 5);
}

TEST_CASE ("Filters compare numbers as they are shown")
{
    Shelf shelf;
    CHECK (shelf.count ("bpm=125..127") == 3);
    CHECK (shelf.count ("bpm=127-125") == 3);
    CHECK (shelf.find ("bpm=126") == Titles { halcyon });
    CHECK (shelf.find ("bpm=126.4") == Titles { halcyon });
    CHECK (shelf.find ("bpm=126.1").empty());
    CHECK (shelf.count ("bpm>=126") == 3);
    CHECK (shelf.count ("bpm<126") == 2);
    CHECK (shelf.count ("bpm=126..") == 3);
    CHECK (shelf.count ("bpm:..126") == 2);
    CHECK (shelf.count ("bpm~127") == 4);                   // 63.5 is heard at 127 as well
    CHECK (shelf.count ("energy=8") == 2);                  // 8.4 is shown as 8
    CHECK (shelf.count ("energy>=8") == 2);
    CHECK (shelf.count ("energy>8") == 0);
    CHECK (shelf.count ("energy=7..8") == 3);
    CHECK (shelf.find ("year=2016..") == Titles { rooms });
    CHECK (shelf.count ("rating>=3") == 2);
    CHECK (shelf.count ("rating>3") == 1);
    CHECK (shelf.find ("length=3:30..3:40") == Titles { dont });
    CHECK (shelf.find ("length<4m") == Titles { dont });
}

TEST_CASE ("Filters for keys take every way to write one")
{
    Shelf shelf;
    CHECK (shelf.count ("key=8A") == 2);
    CHECK (shelf.count ("key=Am") == 2);
    CHECK (shelf.count ("key~8A") == 4);                    // the same, the relative and the neighbor
    CHECK (shelf.count ("key=4A|9A") == 2);
    CHECK (shelf.find ("-key~8A") == Titles { undertow });
}

TEST_CASE ("Filters for what has been done with a track")
{
    Shelf shelf;
    CHECK (shelf.find ("played=yes") == Titles { halcyon });
    CHECK (shelf.count ("played=no") == 4);
    CHECK (shelf.find ("played<7d") == Titles { halcyon });
    CHECK (shelf.count ("played>7d") == 4);                 // never is longer ago than a week
    CHECK (shelf.count ("played<2d") == 0);
    CHECK (shelf.count ("added<30d") == 3);
    CHECK (shelf.count ("added>1y") == 1);
    CHECK (shelf.count ("added<2020-01-01") == 0);
    CHECK (shelf.count ("added>2020-01-01") == 5);
    CHECK (shelf.find ("tag=peak") == Titles { halcyon });
    CHECK (shelf.find ("vocals=yes") == Titles { cafe });
    CHECK (shelf.count ("vocals=no") == 3);                 // not the one that hasn't been analyzed
    CHECK (shelf.find ("analyzed=no") == Titles { dont });
    REQUIRE (shelf.library->setHasStems (shelf.ids[0], true));
    CHECK (shelf.find ("stems=yes") == Titles { rooms });
    CHECK (shelf.count ("genre=house") == 2);
    CHECK (shelf.count ("genre=\"deep house\"") == 1);
    CHECK (shelf.count ("genre='deep house'|techno") == 0 + 1);
    CHECK (shelf.count ("genre=techno|deep") == 2);
    CHECK (shelf.find ("house energy>=6 rating>=3 played=no") == Titles { rooms });
}

TEST_CASE ("What isn't understood is searched for as a word, with a notice")
{
    Shelf shelf;
    const auto unknown = shelf.library->search ({ "key=value" });
    CHECK (unknown.total == 1);
    REQUIRE (unknown.notices.size() == 1);
    CHECK (unknown.notices[0] == "\"value\" is no value for key, so \"key=value\" was searched for as a word");

    const auto other = shelf.library->search ({ "mood=dark" });
    CHECK (other.total == 0);
    CHECK (other.notices == Titles { "There is no filter \"mood\", so \"mood=dark\" was searched for as a word" });

    // While somebody types, a filter without its value must not empty the list.
    for (const auto* text : { "bpm=", "bpm>", "key~", "artist=", "crate=", "played=", "rooms bpm=" })
    {
        INFO (text);
        CHECK (shelf.count (text) >= 1);
        CHECK (shelf.library->search ({ text }).notices.empty());
    }
    for (const auto* text : { "\"", "-", "=", "bpm=..", "'", "bpm=1..x", "artist='", "\xff\xfe", "((", "- -" }) CHECK (shelf.count (text) >= 0);

    const auto crate = shelf.library->search ({ "crate=nothing" });
    CHECK (crate.total == 0);
    CHECK (crate.notices.size() == 1);
}

TEST_CASE ("Results are sorted, with what isn't known last")
{
    Shelf shelf;
    const auto sorted = [&] (SortBy by, bool descending) { return titles (shelf.library->search ({ "", {}, {}, by, descending, 0, 0 })); };
    CHECK (sorted (SortBy::title, false) == Titles { cafe, dont, halcyon, rooms, undertow });
    CHECK (sorted (SortBy::title, true) == Titles { undertow, rooms, halcyon, dont, cafe });
    CHECK (sorted (SortBy::artist, false) == Titles { dont, cafe, rooms, halcyon, undertow });
    CHECK (sorted (SortBy::bpm, false) == Titles { cafe, undertow, halcyon, rooms, dont });
    CHECK (sorted (SortBy::energy, false).back() == dont);
    CHECK (sorted (SortBy::energy, true) == Titles { undertow, rooms, halcyon, cafe, dont });
    CHECK (sorted (SortBy::lastPlayed, true).front() == halcyon);
    CHECK (sorted (SortBy::rating, true).front() == rooms);

    const auto page = shelf.library->search ({ "", {}, {}, SortBy::bpm, false, 2, 1 });
    CHECK (page.total == 5);
    CHECK (titles (page) == Titles { undertow, halcyon });

    // The alphabet follows when a title changes.
    auto t = *shelf.library->find (shelf.ids[0]);
    t.title = "Aaa";
    REQUIRE (shelf.library->update (t));
    CHECK (sorted (SortBy::title, false).front() == "Aaa");
}

TEST_CASE ("Smart crates follow their rule, and rules can refer to crates")
{
    Shelf shelf;
    auto& library = *shelf.library;
    const auto folder = *library.createCrate ({ 0, 0, Crate::Kind::folder, "Friday", {}, 0, 0 });
    const auto peak = *library.createCrate ({ 0, folder, Crate::Kind::crate, "Peak time", {}, 0, 0 });
    REQUIRE (library.addToCrate (peak, { shelf.ids[2], shelf.ids[0], shelf.ids[2] }));
    const auto fast = *library.createCrate ({ 0, folder, Crate::Kind::smart, "Loved", "rating>=3", 0, 0 });
    const auto both = *library.createCrate ({ 0, 0, Crate::Kind::smart, "Both", "crate='peak time' crate=loved -techno", 0, 0 });

    CHECK (titles (library.tracksIn (peak)) == Titles { halcyon, rooms, halcyon });
    CHECK (library.tracksIn (fast).size() == 2);
    CHECK (library.tracksIn (folder).size() == 2);
    CHECK (titles (library.tracksIn (both)) == Titles { rooms });
    CHECK_FALSE (library.addToCrate (fast, { shelf.ids[1] }));

    auto t = *library.find (shelf.ids[1]);
    t.rating = 4;
    REQUIRE (library.update (t));
    CHECK (library.tracksIn (fast).size() == 3);

    CHECK (titles (library.search ({ "", peak, {}, SortBy::position, false, 0, 0 })) == Titles { halcyon, rooms, halcyon });
    CHECK (titles (library.search ({ "voss", peak })) == Titles { rooms });
    CHECK (shelf.count ("crate=\"friday/peak time\"") == 2);
    CHECK (shelf.count ("-crate='peak time'") == 3);
    CHECK (shelf.count ("crate=c" + std::to_string (peak)) == 2);

    // Two that refer to each other end somewhere.
    const auto a = *library.createCrate ({ 0, 0, Crate::Kind::smart, "Loop A", "crate='loop b'", 0, 0 });
    REQUIRE (library.createCrate ({ 0, 0, Crate::Kind::smart, "Loop B", "crate='loop a'", 0, 0 }));
    CHECK (library.tracksIn (a).empty());
}

TEST_CASE ("Rules that refer to each other in a circle end quickly")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    std::vector<Track> tracks;
    for (int i = 0; i < 1000; ++i) tracks.push_back (track ("A", std::to_string (i)));
    put (*library, tracks);

    std::string all;
    for (int i = 0; i < 12; ++i) all += "-crate=c" + std::to_string (i) + " ";
    std::vector<CrateId> crates;
    for (int i = 0; i < 12; ++i) crates.push_back (*library->createCrate ({ 0, 0, Crate::Kind::smart, "c" + std::to_string (i), all, 0, 0 }));

    // Without a memory of what is known already, this would take 12 to the power of 12 looks.
    const auto first = library->tracksIn (crates[0]).size();
    CHECK (library->crates()[0].trackCount == (int) first);
}

TEST_CASE ("Text is compared without case, accents and apostrophes")
{
    CHECK (folded ("\xc3\x84\xc3\x96 Stra\xc3\x9f""e") == "ao strasse");
    CHECK (folded ("\xd0\x9a\xd0\x98\xd0\x9d\xd0\x9e") == "\xd0\xba\xd0\xb8\xd0\xbd\xd0\xbe");        // Cyrillic
    CHECK (folded ("Rock'n'Roll") == "rocknroll");
    CHECK (folded ("\xff broken") == "\xff broken");
    CHECK (composed ("e\xcc\x81") == "\xc3\xa9");
}
