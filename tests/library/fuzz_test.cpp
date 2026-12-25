#include "AudioFiles.h"
#include <catch2/catch_get_random_seed.hpp>
#include <random>

/** Damaged input, made anew from the seed of each run, which is printed when something fails. What must hold: no
    crash, no endless loop, a library that says what it has, and an undo that takes all of it back. */
using namespace spritz;
using namespace spritz::library;
using namespace spritz::library::tests;

namespace
{
class Damage
{
public:
    explicit Damage (unsigned seed) : random (seed) {}

    std::size_t below (std::size_t limit)       { return limit > 0 ? random() % limit : 0; }

    std::string operator() (std::string text)
    {
        static const std::vector<std::string> nasty { "\xff\xff\xff\xff", std::string (4, '\0'), "\x7f\xff\xff\xff", "-1", "1e300", "nan", "99999999999999999999", "\"", "<", ">",
                                                      "%00", "%ff", "../", "file://", "\n", "\xed\xa0\x80", "\xef\xbb\xbf", "&#0;", "&amp;", "otrk", "ptrk" };
        for (auto times = 1 + below (6); times > 0; --times)
        {
            const auto at = below (text.size() + 1), length = std::min (below (32), text.size() - at);
            const auto& piece = nasty[below (nasty.size())];
            switch (below (6))
            {
                case 0: if (at < text.size()) text[at] = (char) (text[at] ^ (1 << below (8))); break;
                case 1: if (at < text.size()) text[at] = (char) random(); break;
                case 2: text.insert (at, piece); break;
                case 3: text.replace (at, std::min (piece.size(), text.size() - at), piece); break;
                case 4: text.erase (at, length); break;
                case 5: if (below (8) == 0) text.resize (at); else text.insert (at, text.substr (at, length)); break;
            }
        }
        return text;
    }

private:
    std::mt19937 random;
};

void checkImport (Library& library, const ImportReport& report)
{
    REQUIRE (library.size() == report.added);
    for (auto& crate : library.crates()) REQUIRE (library.tracksIn (crate.id).size() == (std::size_t) crate.trackCount);
    REQUIRE (library.search ({ "bpm=60..200 -deep", {}, {}, SortBy::duration, false, 0, 0 }).total <= library.size());

    if (library.size() > 0)
    {
        const auto some = library.search ({}).items[0].track->id;
        REQUIRE (library.setAnalysis (some, analysisWith (123, "8A", 5)));          // compares the grids and moves cues
    }
    while (library.undo()) {}
    REQUIRE (library.size() == 0);
    REQUIRE (library.crates().empty());
}
}

TEST_CASE ("Damaged libraries of other programs are read as far as they go")
{
    Damage damage (Catch::getSeed());
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");

    const auto rekordbox = contentOf (dataFolder + "/rekordbox.xml");
    const auto database = contentOf (dataFolder + "/serato-library/_Serato_/database V2"), crate = contentOf (dataFolder + "/serato-library/_Serato_/Subcrates/French House.crate");
    const std::string playlist = "#EXTM3U\n#EXTINF:215,Mira Voss - Rooms\n/music/rooms.mp3\n..\\other\\caf\xc3\xa9%20one.wav\nfile://localhost/D:/x%2Fy.flac\n#EXTINF:-1,\n#PLAYLIST:x\nplain.wav\n";
    const auto song = mp3With (folder, "song.mp3", "id3-hotcues-with-names"), film = mp4With (folder, "film.m4a", "mp4-hotcues-and-loops");
    const auto ogg = oggWith (folder, "song.ogg", "ogg-hotcues-and-loops"), flac = flacWith (folder, "song.flac", "flac-hotcues-and-loops");
    std::map<std::string, std::string> songs;
    std::string list;
    for (const auto& file : { song, film, ogg, flac }) { songs[file] = contentOf (file); list += file + "\n"; }

    // Serato's database with the paths of songs that are there, so that their tags are read.
    std::string found;
    for (auto& [file, content] : songs)
    {
        std::string path;
        for (const auto c : file) { path += '\0'; path += c; }                      // the paths of the tests are plain letters
        const auto record = "pfil" + number32 ((std::uint32_t) path.size()) + path;
        found += "otrk" + number32 ((std::uint32_t) record.size()) + record;
    }

    for (int round = 0; round < 60; ++round)
    {
        checkImport (*library, importRekordboxXml (*library, folder.write ("damaged.xml", damage (rekordbox))));
        checkImport (*library, importPlaylist (*library, folder.write ("damaged.m3u", damage (playlist + list))));

        for (auto& [file, content] : songs) std::ofstream (toPath (file), std::ios::binary) << damage (content);
        folder.write ("_Serato_/database V2", (round % 2 == 0 ? damage (database) : database) + found);
        folder.write ("_Serato_/Subcrates/A%%B.crate", damage (crate));
        checkImport (*library, importSerato (*library, folder / "_Serato_"));
    }
}

TEST_CASE ("Whatever is typed into the search gives an answer")
{
    Damage damage (Catch::getSeed());
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    std::vector<Track> tracks;
    for (int i = 0; i < 40; ++i) tracks.push_back (track (i % 2 == 0 ? "Beyonc\xc3\xa9" : "Oru", "Song " + std::to_string (i), 90 + i, "8A", (float) (i % 10)));
    put (*library, tracks);

    const std::vector<std::string> pieces { "bpm=122..128", "key~8A", "key=8A|9A", "energy>=6", "genre=house", "artist='oru'", "\"song 1\"", "year=2015..", "played=no", "added<30d",
                                            "added=2026-12-24", "crate='A'", "length>5:30", "-", "=", "~", "..", "rating>=3", "song", "vocals=no", "lastplayed=1h", "bpm~98", "|", "'" };
    const auto something = [&]
    {
        std::string text;
        for (auto count = 1 + damage.below (4); count > 0; --count) text += pieces[damage.below (pieces.size())] + (damage.below (5) == 0 ? "" : " ");
        return damage.below (3) == 0 ? text : damage (text);
    };

    for (int round = 0; round < 1500; ++round)
    {
        const auto text = something();
        INFO (text);
        const auto found = library->search ({ text, {}, {}, (SortBy) damage.below (12), damage.below (2) == 0, 0, 0 });
        REQUIRE (found.items.size() == (std::size_t) found.total);

        // A rule finds what the same search finds, until another crate is named like the one in it.
        if (round % 25 != 0) continue;
        const auto crate = library->createCrate ({ 0, 0, Crate::Kind::smart, "A", text, 0, 0 });
        REQUIRE (crate);
        REQUIRE (library->tracksIn (*crate).size() <= 40);
        if (round % 100 == 0) while (library->crates().size() > 1) library->undo();
    }
}
