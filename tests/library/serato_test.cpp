#include "AudioFiles.h"
#include "library/import/SeratoLibrary.h"
#include "library/import/SeratoRecords.h"
#include "library/import/SeratoTags.h"
#include <SQLiteCpp/SQLiteCpp.h>
#include <algorithm>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace spritz;
using namespace spritz::library;
using namespace spritz::library::tests;
using Catch::Matchers::WithinAbs;

namespace
{
SeratoMarks marksOf (const std::string& file)
{
    auto marks = readSeratoTags (file);
    if (! marks) FAIL (marks.error().message);
    return *marks;
}

const Cue* slot (const std::vector<Cue>& cues, int number)
{
    const auto found = std::find_if (cues.begin(), cues.end(), [&] (auto& c) { return c.slot == number; });
    return found != cues.end() ? &*found : nullptr;
}
}

// What is expected of the samples was read out of them with an independent program.

TEST_CASE ("Serato's cues are read from MP3 files, with names and colors")
{
    TemporaryFolder folder;
    const auto named = marksOf (mp3With (folder, "named.mp3", "id3-hotcues-with-names"));
    REQUIRE (named.cues.size() == 3);
    CHECK (named.cues[0] == Cue { 0, 0, 0, "Hello, World!", 0xcc0000 });
    CHECK (named.cues[1] == Cue { 1, 218.456, 0, "\xc3\xa4\xc3\xb6\xc3\xbc\xc3\x9f", 0xcc8800 });
    CHECK (named.cues[2].seconds == 60.004);
    CHECK_THAT (named.grid.secondsAt (0), WithinAbs (0.305, 0.0005));
    CHECK_THAT (named.grid.bpm(), WithinAbs (115, 1e-3));

    const auto many = marksOf (mp3With (folder, "many.MP3", "id3-hotcue-positions-00m"));
    REQUIRE (many.cues.size() == 5);
    CHECK (many.cues[3].seconds == 0.108);
    CHECK (many.cues[4].color == 0x00cc00);

    const auto loops = marksOf (mp3With (folder, "loops.mp3", "id3-saved-loops"));
    REQUIRE (loops.cues.size() == 4);
    CHECK (loops.cues[3].slot == 11);
    CHECK_THAT (loops.cues[3].loopSeconds, WithinAbs (2.086, 1e-9));
    CHECK (loops.cues[3].name == "Test");
}

TEST_CASE ("Serato's cues are read from FLAC, MP4 and Ogg files")
{
    TemporaryFolder folder;

    const auto flac = marksOf (flacWith (folder, "a.flac", "flac-hotcues-and-loops"));
    CHECK (flac.cues.size() == 8);
    REQUIRE (slot (flac.cues, 7) != nullptr);
    CHECK (*slot (flac.cues, 7) == Cue { 7, 213.391, 0, "End of Track", 0x8800cc });
    REQUIRE (slot (flac.cues, 10) != nullptr);
    CHECK (slot (flac.cues, 10)->name == "Electric Guitar");
    CHECK_THAT (slot (flac.cues, 10)->loopSeconds, WithinAbs (8.348, 1e-9));
    CHECK_THAT (flac.grid.bpm(), WithinAbs (115, 1e-3));

    const auto mp4 = marksOf (mp4With (folder, "a.m4a", "mp4-hotcues-and-loops"));
    CHECK (mp4.cues.size() == 9);
    REQUIRE (slot (mp4.cues, 1) != nullptr);
    CHECK (*slot (mp4.cues, 1) == Cue { 1, 21.124, 0, "After Intro", 0xcc8800 });
    CHECK (mp4.grid.isValid());

    const auto ogg = marksOf (oggWith (folder, "a.ogg", "ogg-hotcues-and-loops"));
    CHECK (ogg.cues.size() == 9);
    REQUIRE (slot (ogg.cues, 3) != nullptr);
    CHECK (*slot (ogg.cues, 3) == Cue { 3, 21.124, 0, "Main Start", 0xcccc00 });
    CHECK_THAT (ogg.grid.secondsAt (0), WithinAbs (0.254858, 1e-6));
    CHECK_THAT (ogg.grid.bpm(), WithinAbs (115, 1e-6));
}

TEST_CASE ("The older of Serato's tags has the last word on cues")
{
    const auto file = [] (const std::string& tag) { return contentOf (dataFolder + "/serato-tags/id3-hotcue-positions-00m/" + tag + ".octet-stream"); };
    auto older = file ("Serato Markers_");
    const auto entry = [&] (int i) { return 6 + (std::size_t) i * 22; };

    older[entry (2)] = 0x7f;                                // the third cue was deleted
    older[entry (1) + 4] = (char) (older[entry (1) + 4] ^ 1);                      // the second moved by a millisecond
    SeratoMarks marks;
    readMarkers2 (file ("Serato Markers2"), marks);
    readMarkers1 (older, marks);
    CHECK (marks.cues.size() == 4);
    CHECK (slot (marks.cues, 2) == nullptr);
    CHECK_THAT (slot (marks.cues, 1)->seconds, WithinAbs (218.457, 1e-9));
}

TEST_CASE ("Grids with several marks keep their tempo changes")
{
    const auto single = [] (float f) { return number32 (std::bit_cast<std::uint32_t> (f)); };
    const auto grid = std::string ("\x01\x00", 2) + number32 (3) + single (1.0f) + number32 (32) + single (17.0f) + number32 (64) + single (47.0f) + single (130.0f) + "\x37";
    SeratoMarks marks;
    readBeatGrid (grid, marks);
    REQUIRE (marks.grid.isValid());
    CHECK_THAT (marks.grid.bpmAt (10), WithinAbs (120, 1e-6));
    CHECK_THAT (marks.grid.bpmAt (60), WithinAbs (128, 1e-6));
    CHECK_THAT (marks.grid.bpmAt (200), WithinAbs (130, 1e-6));
    CHECK_THAT (marks.grid.secondsAt (0), WithinAbs (1, 1e-6));
}

TEST_CASE ("Damaged tags cost what is damaged and nothing else")
{
    for (const auto* folder : { "id3-hotcues-with-names", "id3-saved-loops" })
        for (const auto* name : { "Serato Markers2", "Serato Markers_", "Serato BeatGrid" })
        {
            const auto whole = contentOf (dataFolder + "/serato-tags/" + folder + "/" + name + ".octet-stream");
            for (std::size_t size = 0; size < whole.size(); ++size)
            {
                auto damaged = whole;
                damaged[size] = (char) (damaged[size] + 85);
                for (const auto& content : { whole.substr (0, size), damaged })
                {
                    SeratoMarks marks;
                    readMarkers2 (content, marks);
                    readMarkers1 (content, marks);
                    readBeatGrid (content, marks);
                    REQUIRE (marks.cues.size() < 20);
                }
            }
        }
}

TEST_CASE ("A library of Serato 3 comes with its crates and what is in the files")
{
    TemporaryFolder folder;
    std::filesystem::copy (toPath (dataFolder + "/serato-library"), folder.path / "usb", std::filesystem::copy_options::recursive);
    const auto subcrates = folder.path / "usb/_Serato_/Subcrates";
    std::filesystem::copy_file (subcrates / "80s Mashup.crate", subcrates / "French House%%Deep.crate");
    const auto file = mp3With (folder, "usb/Pete Heller - Big Love (Vaudafunk 2019 Reinterpretation).mp3", "id3-hotcues-with-names");
    const auto before = contentOf (file), databaseBefore = contentOf (folder / "usb/_Serato_/database V2");

    auto library = openLibrary (folder / "library.db");
    const auto report = importSerato (*library, folder / "usb/_Serato_");
    CHECK (report.added == 4);
    CHECK (report.missing == 3);
    CHECK (report.crates == 3);
    CHECK (report.problems.empty());

    const auto t = library->findPath (file);
    REQUIRE (t != nullptr);
    CHECK (t->title == "Big Love (Vaudafunk 2019 Reinterpretation)");
    CHECK (t->artist == "Pete Heller");
    CHECK (t->year == 2019);
    CHECK (t->fileBpm == 123);
    CHECK (t->fileKey == "Am");
    CHECK (t->comment == "vaudafunk@gmail.com");
    CHECK_THAT (t->seconds, WithinAbs (439.64, 1e-9));
    CHECK (t->addedAt == 0x5e3c07ea);
    CHECK (t->cues.size() == 3);
    CHECK (t->fileGrid.isValid());
    CHECK (t->color == 0);
    CHECK_FALSE (t->isMissing);
    CHECK (library->search ({ "cassius" }).items.at (0).track->color == 0xffdd99);
    CHECK (library->search ({ "cassius" }).items.at (0).track->isMissing);

    // The crate with another in it is a folder with both.
    CHECK (library->search ({ "crate='serato/french house/french house'" }).total == 2);
    CHECK (library->search ({ "crate='serato/french house/deep'" }).total == 1);
    CHECK (library->search ({ "crate='serato/80s mashup'" }).total == 1);

    // Again: nothing new, and nothing in the other library is touched.
    const auto again = importSerato (*library, folder / "usb");
    CHECK (again.added == 0);
    CHECK (again.updated == 0);
    CHECK (library->crates().size() == 5);
    CHECK (contentOf (file) == before);
    CHECK (contentOf (folder / "usb/_Serato_/database V2") == databaseBefore);

    library->undo();
    CHECK (library->size() == 0);
    CHECK (library->crates().empty());
}

TEST_CASE ("A damaged database of Serato gives what comes after the damage too")
{
    TemporaryFolder folder;
    auto database = contentOf (dataFolder + "/serato-library/_Serato_/database V2");
    const auto second = database.find ("otrk", database.find ("otrk") + 1);
    database[second + 4] = 0x7f;                            // a length far beyond the end
    folder.write ("_Serato_/database V2", database);

    const auto collection = readSeratoFolder (folder / "_Serato_");
    REQUIRE (collection);
    CHECK (collection->tracks.size() == 3);
    CHECK (collection->problems.size() == 1);
    CHECK_FALSE (readSeratoFolder (folder / "nothing"));
}

TEST_CASE ("A library of Serato 4 is read from its database, which stays as it was")
{
    TemporaryFolder folder;
    const auto file = folder / "Library/root.sqlite";
    const auto song = folder.write ("music/song.wav");
    std::filesystem::create_directories (folder.path / "Library");
    {
        // The tables and columns that are read, as they are in version 202.
        SQLite::Database db (file, SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        db.exec ("CREATE TABLE location (id INTEGER PRIMARY KEY, path TEXT);"
                 "CREATE TABLE asset (id INTEGER PRIMARY KEY, location_id INTEGER, portable_id TEXT, name TEXT, artist TEXT, album TEXT, genre TEXT, comments TEXT, label TEXT, "
                 "  key TEXT, year TEXT, bpm REAL, length_ms INTEGER, rating REAL, color INTEGER, time_added INTEGER, dj_play_count INTEGER);"
                 "CREATE TABLE container (id INTEGER PRIMARY KEY, parent_id INTEGER, name TEXT, type INTEGER, list_order INTEGER);"
                 "CREATE TABLE location_container (id INTEGER PRIMARY KEY, container_id INTEGER, location_id INTEGER);"
                 "CREATE TABLE container_asset (id INTEGER PRIMARY KEY, asset_id INTEGER, location_container_id INTEGER, list_order INTEGER);"
                 "INSERT INTO location VALUES (1, NULL);"
                 "INSERT INTO container VALUES (1, NULL, 'root', 0, 0), (2, 1, 'Warm up', 1, 1), (3, 1, 'Later', 1, 0);"
                 "INSERT INTO location_container VALUES (7, 2, 1);"
                 "INSERT INTO container_asset VALUES (1, 11, 7, 2), (2, 10, 7, 1);"
                 "PRAGMA user_version = 202");
        SQLite::Statement add (db, "INSERT INTO asset VALUES (?, 1, ?, ?, 'Oru', '', 'Techno', '', '', '9A', '2020', 126.5, 215500, 0.8, 16711680, 1700000000, 3)");
        add.bind (1, 10); add.bind (2, fromPath (toPath (song).relative_path())); add.bind (3, "Halcyon"); add.exec();
        add.reset();
        add.bind (1, 11); add.bind (2, "music/gone.mp3"); add.bind (3, "Gone"); add.exec();
    }
    const auto before = contentOf (file);

    auto library = openLibrary (folder / "library.db");
    const auto report = importSerato (*library, folder / "Library");
    CHECK (report.problems.empty());
    CHECK (report.added == 2);
    CHECK (report.missing == 1);
    CHECK (report.crates == 2);

    const auto t = library->findPath (song);
    REQUIRE (t != nullptr);
    CHECK (t->title == "Halcyon");
    CHECK (t->rating == 4);
    CHECK (t->year == 2020);
    CHECK (t->playCount == 3);
    CHECK (t->color == 0xff0000);
    CHECK_THAT (t->seconds, WithinAbs (215.5, 1e-9));

    CrateId warmUp = 0;
    for (auto& c : library->crates()) if (c.name == "Warm up") warmUp = c.id;
    CHECK (titles (library->tracksIn (warmUp)) == Titles { "Halcyon", "Gone" });

    CHECK (contentOf (file) == before);
    CHECK (std::distance (std::filesystem::directory_iterator (folder.path / "Library"), std::filesystem::directory_iterator()) == 1);
}
