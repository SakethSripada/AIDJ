#include "LibraryTestTools.h"
#include <map>

using namespace spritz;
using namespace spritz::library;
using namespace spritz::library::tests;

namespace
{
/** The length of a test file is that of its content. */
Result<analysis::TagData> readLength (const std::string& file)
{
    analysis::TagData tags;
    tags.title = fileStem (file);
    tags.seconds = (double) contentOf (file).size();
    return tags;
}
}

TEST_CASE ("Looking through a folder again finds what is new, moved and gone")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    library->setTagReader (readLength);
    for (const auto* name : { "music/stays.wav", "music/moves.wav", "music/goes.wav", "elsewhere/goes.wav" }) folder.write (name);
    REQUIRE (library->rescan (folder / "music").added == 3);
    const auto moved = library->findPath (folder / "music/moves.wav")->id;

    std::filesystem::create_directories (folder.path / "music/deep");
    std::filesystem::rename (folder.path / "music/moves.wav", folder.path / "music/deep/moves.wav");
    std::filesystem::remove (folder.path / "music/goes.wav");
    folder.write ("music/new.wav");

    const auto report = library->rescan (folder / "music/");
    CHECK (report.added == 1);
    CHECK (report.updated == 1);
    CHECK (report.missing == 1);
    CHECK (report.problems.empty());
    CHECK (library->find (moved)->path == folder / "music/deep/moves.wav");
    CHECK (titles (library->search ({ "missing=yes" })) == Titles { "goes" });

    // Nothing has changed since, and a file that comes back is known.
    const auto again = library->rescan (folder / "music");
    CHECK (again.added + again.updated == 0);
    CHECK (again.missing == 1);
    folder.write ("music/goes.wav");
    CHECK (library->rescan (folder / "music").updated == 1);
    CHECK (library->search ({ "missing=yes" }).total == 0);
}

TEST_CASE ("A drive that isn't connected doesn't mark its tracks")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    library->rescan (fromPath (std::filesystem::path (folder.write ("drive/a.wav")).parent_path()));
    std::filesystem::rename (folder.path / "drive", folder.path / "unplugged");
    CHECK (library->rescan (folder / "drive").problems.size() == 1);
    CHECK (library->search ({ "missing=yes" }).total == 0);
}

TEST_CASE ("A whole collection under another name is the same collection")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    library->setTagReader (readLength);

    // Every album has files with the same names and lengths, as with "01 Intro.wav".
    constexpr int numAlbums = 40, numSongs = 10;
    for (int album = 0; album < numAlbums; ++album)
        for (int song = 0; song < numSongs; ++song) folder.write ("music/Album " + std::to_string (album) + "/" + std::to_string (song) + ".wav");
    REQUIRE (library->rescan (folder / "music").added == numAlbums * numSongs);

    std::map<TrackId, std::string> before;
    for (auto& m : library->search ({}).items) before[m.track->id] = m.track->path.substr ((folder / "music").size());
    std::filesystem::rename (folder.path / "music", folder.path / "sounds");

    const auto report = library->rescan (folder / "sounds");
    CHECK (report.added == 0);
    CHECK (report.updated == numAlbums * numSongs);
    int numWrong = 0;
    for (auto& [id, end] : before) if (library->find (id)->path != folder / "sounds" + end) ++numWrong;
    CHECK (numWrong == 0);

    library->undo();
    for (auto& [id, end] : before) if (library->find (id)->path != folder / "music" + end) ++numWrong;
    CHECK (numWrong == 0);
}

TEST_CASE ("A set is written down as a text with times and as a playlist")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    auto first = track ("Mira Voss", "Rooms");
    first.path = folder.write ("rooms.wav");
    first.seconds = 200.4;
    auto last = track ("", "Untitled");
    last.title += "\nline";
    const auto ids = put (*library, { first, track ("Oru", "Halcyon"), last });

    library->notePlayed ({ ids[2], 5, 60, "Thursday" });
    library->notePlayed ({ ids[0], 1000, 300, "Friday" });
    library->notePlayed ({ ids[1], 1285, 300, "Friday" });
    library->notePlayed ({ ids[2], 1000 + 3600 + 65, 300, "Friday" });
    REQUIRE (library->remove (ids[1]));

    REQUIRE (exportHistory (*library, "Friday", folder / "friday.txt"));
    CHECK (contentOf (folder / "friday.txt") == "Friday\n\n0:00:00  Mira Voss - Rooms\n0:04:45  Oru - Halcyon\n1:01:05  Untitled line\n");

    REQUIRE (exportHistory (*library, "Friday", folder / "friday.M3U8"));
    CHECK (contentOf (folder / "friday.M3U8").starts_with ("#EXTM3U\n#EXTINF:200,Mira Voss - Rooms\n" + first.path + "\n#EXTINF:0,Untitled line\n"));
    const auto report = importPlaylist (*library, folder / "friday.M3U8");
    CHECK (report.added == 0);
    CHECK (report.crates == 1);

    CHECK_FALSE (exportHistory (*library, "Sunday", folder / "sunday.txt"));
    CHECK_FALSE (exportHistory (*library, "Friday", folder / "no/such/folder.txt"));
}
