#include "LibraryTestTools.h"
#include "library/Backups.h"
#include "library/Codec.h"
#include "library/Schema.h"
#include <SQLiteCpp/SQLiteCpp.h>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include <thread>

using namespace spritz;
using namespace spritz::library;
using namespace spritz::library::tests;
using Catch::Matchers::WithinAbs;

namespace
{
std::shared_ptr<TrackAnalysis> fullAnalysis()
{
    auto a = analysisWith (124.03, "8A", 7.3f, 180);
    a->grid = BeatGrid::fromAnchors ({ { -2, 0.1 }, { 300, 146.21 }, { 720, 349.9 } });
    a->grid.beatsPerBar = 3;
    a->loudness = -8.25f;
    a->truePeak = 0.4f;
    a->tuningCents = -13;
    a->audibleStart = 0.08;
    a->sections = { { Section::Kind::intro, 0, 32, 4.5f, true, false, false, 0.9f }, { Section::Kind::drop, 32, 148, 8, true, true, true, 0.7f } };
    a->phrases = { 0, 8, 16, 32, 40 };
    a->barEnergy = { 1, 4.5f, 10, 7.25f };
    a->stemActivity = { { 0, 1, 0.5f, 0.25f }, { 1, 1, 1, 1 } };
    a->stemActivityIsEstimated = false;
    a->vocals = { { 128, 140.5 }, { 192, 260 } };
    return a;
}

analysis::TagData tagsOf (const std::string& file)
{
    analysis::TagData tags;
    tags.title = "Title of " + fileStem (file);
    tags.artist = "Somebody";
    tags.seconds = 200 + (double) fileStem (file).size();
    tags.bpm = 124;
    return tags;
}
}

TEST_CASE ("Files are added once, with what their tags say")
{
    TemporaryFolder folder;
    folder.write ("music/b.flac");
    folder.write ("music/deep/a.mp3");
    folder.write ("music/cover.jpg");
    folder.write ("music/._b.flac");
    folder.write ("music/broken.wav");

    auto library = openLibrary (folder / "library.db");
    library->setTagReader ([] (const std::string& file) -> Result<analysis::TagData>
    {
        if (fileStem (file) == "broken") return Error { "no sound in it" };
        return tagsOf (file);
    });

    const auto report = library->add ({ folder / "music", folder / "nothing.mp3" });
    CHECK (report.added == 2);
    CHECK (report.missing == 1);
    REQUIRE (report.problems.size() == 2);
    CHECK (report.problems[0].find ("no sound in it") != std::string::npos);

    const auto a = library->findPath (folder / "music/deep/a.mp3");
    REQUIRE (a != nullptr);
    CHECK (a->title == "Title of a");
    CHECK (a->fileBpm == 124);
    CHECK (a->addedAt > 1'700'000'000);

    CHECK (library->add ({ folder / "music" }).added == 0);
    CHECK (library->add ({ folder.write ("new/c.wav"), folder / "new" }).added == 1);
    library->undo();
    CHECK (library->size() == 2);
}

TEST_CASE ("Without tags, a track is named after its file")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    library->add ({ folder.write ("Mira Voss - Rooms.wav"), folder.write ("untitled.wav") });
    CHECK (titles (library->search ({})) == Titles { "Rooms", "untitled" });
    CHECK (library->search ({}).items[0].track->artist == "Mira Voss");
}

TEST_CASE ("A file that was moved is found again, with everything known about it")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    library->setTagReader ([] (const std::string& file) -> Result<analysis::TagData> { return tagsOf (file); });
    library->add ({ folder.write ("old/song.mp3") });
    auto edited = *library->search ({}).items[0].track;
    edited.rating = 4;
    REQUIRE (library->update (edited));

    folder.write ("new/song.mp3");
    SECTION ("A copy is another track")
    {
        CHECK (library->add ({ folder / "new" }).added == 1);
        CHECK (library->size() == 2);
    }
    SECTION ("One that is gone from its old place is the same")
    {
        std::filesystem::remove (folder.path / "old/song.mp3");
        const auto report = library->add ({ folder / "new" });
        CHECK (report.added == 0);
        CHECK (report.updated == 1);
        CHECK (library->find (edited.id)->path == folder / "new/song.mp3");
        CHECK (library->find (edited.id)->rating == 4);
        CHECK (library->undo() == "found again 1 track");
        CHECK (library->find (edited.id)->path == folder / "old/song.mp3");
    }
}

TEST_CASE ("Everything is there again after closing and opening")
{
    TemporaryFolder folder;
    TrackId id = 0;
    CrateId folderId = 0, crateId = 0;
    std::shared_ptr<const TrackAnalysis> known;

    {
        auto library = openLibrary (folder / "library.db");
        auto given = track ("Mira Voss", "Rooms \xc3\xa9");
        given.fileGrid = BeatGrid::steady (0.5, 120);
        given.addedAt = 1'700'000'000;
        id = put (*library, { given })[0];
        REQUIRE (library->setAnalysis (id, fullAnalysis()));

        auto t = *library->find (id);
        t.album = "Doors";
        t.year = 2021;
        t.color = 0x336699;
        t.tags = { "peak", "warm up" };
        t.cues = { { 0, 12.5, 0, "Drop", 0xff0000 }, { Cue::mainCue, 0.25, 0, {}, 0 }, { 9, 30, 7.75, {}, 0 } };
        t.gridIsLocked = true;
        REQUIRE (library->update (t));
        REQUIRE (library->setHasStems (id, true));
        library->notePlayed ({ id, 1'800'000'000, 184.5, "New Year" });

        folderId = *library->createCrate ({ 0, 0, Crate::Kind::folder, "Sets", {}, 0, 0 });
        crateId = *library->createCrate ({ 0, folderId, Crate::Kind::crate, "Friday", {}, 0, 0 });
        REQUIRE (library->addToCrate (crateId, { id, id }));
        known = library->find (id)->analysis;
    }

    auto library = openLibrary (folder / "library.db");
    const auto t = library->find (id);
    REQUIRE (t != nullptr);
    CHECK (t->title == "Rooms \xc3\xa9");
    CHECK (t->album == "Doors");
    CHECK (t->year == 2021);
    CHECK (t->color == 0x336699);
    CHECK (t->tags == std::vector<std::string> { "peak", "warm up" });
    REQUIRE (t->cues.size() == 3);
    CHECK (t->cues[0].slot == Cue::mainCue);
    CHECK (t->cues[1] == Cue { 0, 12.5, 0, "Drop", 0xff0000 });
    CHECK (t->cues[2].loopSeconds == 7.75);
    CHECK (t->gridIsLocked);
    CHECK (t->hasStems);
    CHECK (t->isMissing);
    CHECK (t->fileGrid == BeatGrid::steady (0.5, 120));
    CHECK (t->playCount == 1);
    CHECK (t->lastPlayedAt == 1'800'000'000);
    CHECK (t->addedAt == 1'700'000'000);
    REQUIRE (t->analysis != nullptr);
    CHECK (*t->analysis == *known);

    REQUIRE (library->history().size() == 1);
    CHECK (library->history()[0].set == "New Year");
    CHECK (library->history()[0].secondsHeard == 184.5);

    const auto crates = library->crates();
    REQUIRE (crates.size() == 2);
    CHECK (crates[1].parent == folderId);
    CHECK (crates[1].trackCount == 2);
    CHECK (library->tracksIn (crateId).size() == 2);
}

TEST_CASE ("An analysis keeps what can be heard or seen of it, in little space")
{
    const auto given = fullAnalysis();
    const auto read = unpackAnalysis (pack (*given));
    REQUIRE (read != nullptr);
    CHECK (read->grid == given->grid);
    CHECK (read->sections == given->sections);
    CHECK (read->phrases == given->phrases);
    CHECK (read->vocals == given->vocals);
    CHECK (read->key == given->key);
    CHECK (read->loudness == given->loudness);
    CHECK_THAT (read->barEnergy[1], WithinAbs (4.5, 1e-3));
    CHECK_THAT (read->stemActivity[0][3], WithinAbs (0.25, 0.003));

    // The second time around nothing changes any more.
    CHECK (*unpackAnalysis (pack (*read)) == *read);

    auto usual = *given;
    usual.barEnergy.assign (180, 5);
    usual.stemActivity.assign (180, { 1, 1, 0.5f, 0 });
    CHECK (pack (usual).size() < 1600);

    // Cut off anywhere, it counts as not there and nothing worse happens.
    const auto bytes = pack (*given);
    for (std::size_t size = 0; size < bytes.size(); ++size) CHECK (unpackAnalysis (std::span (bytes).first (size)) == nullptr);
}

TEST_CASE ("Edits, crates and removals are undone one after the other")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    const auto ids = put (*library, { track ("A", "One"), track ("B", "Two"), track ("C", "Three") });
    const auto crate = *library->createCrate ({ 0, 0, Crate::Kind::crate, "Peak", {}, 0, 0 });
    REQUIRE (library->addToCrate (crate, { ids[0], ids[1], ids[2] }));

    auto t = *library->find (ids[1]);
    t.title = "Zwei";
    t.rating = 5;
    REQUIRE (library->update (t));
    REQUIRE (library->setAnalysis (ids[1], analysisWith (120, "8A", 6)));
    REQUIRE (library->remove (ids[1]));
    CHECK (library->find (ids[1]) == nullptr);
    CHECK (library->tracksIn (crate).size() == 2);

    CHECK (library->undo() == "removed \"Zwei\"");
    REQUIRE (library->find (ids[1]) != nullptr);
    CHECK (titles (library->tracksIn (crate)) == Titles { "One", "Zwei", "Three" });

    CHECK (library->undo() == "edited \"Zwei\"");
    CHECK (library->find (ids[1])->title == "Two");
    CHECK (library->find (ids[1])->rating == 0);
    // The analysis came later and not from a person, so it stays.
    CHECK (library->find (ids[1])->analysis != nullptr);

    CHECK (library->undo() == "added tracks to \"Peak\"");
    CHECK (library->tracksIn (crate).empty());
    CHECK (library->undo() == "made the crate \"Peak\"");
    CHECK (library->crates().empty());
    CHECK (library->undo().has_value());                    // the import that put() made
    CHECK (library->size() == 0);
    CHECK_FALSE (library->undo().has_value());
}

TEST_CASE ("Ids of removed tracks are never given to others")
{
    TemporaryFolder folder;
    TrackId removed = 0;
    {
        auto library = openLibrary (folder / "library.db");
        removed = put (*library, { track ("A", "One") })[0];
        REQUIRE (library->remove (removed));
    }
    auto library = openLibrary (folder / "library.db");
    CHECK (put (*library, { track ("B", "Two") })[0] > removed);
}

TEST_CASE ("Tracks move within a crate as a hand would move them")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    const auto ids = put (*library, { track ("X", "a"), track ("X", "b"), track ("X", "c"), track ("X", "d") });
    const auto crate = *library->createCrate ({ 0, 0, Crate::Kind::crate, "C", {}, 0, 0 });
    REQUIRE (library->addToCrate (crate, ids));

    REQUIRE (library->moveInCrate (crate, { 0, 1 }, 3));
    CHECK (titles (library->tracksIn (crate)) == Titles { "c", "a", "b", "d" });
    REQUIRE (library->moveInCrate (crate, { 3, 1 }, 0));
    CHECK (titles (library->tracksIn (crate)) == Titles { "a", "d", "c", "b" });
    REQUIRE (library->addToCrate (crate, { ids[0] }, 2));
    CHECK (titles (library->tracksIn (crate)) == Titles { "a", "d", "a", "c", "b" });
    REQUIRE (library->removeFromCrate (crate, { 0, 4, 99 }));
    CHECK (titles (library->tracksIn (crate)) == Titles { "d", "a", "c" });
    CHECK_FALSE (library->addToCrate (crate, { 12345 }));
}

TEST_CASE ("Folders can't hold themselves, and go with what is in them")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    const auto outer = *library->createCrate ({ 0, 0, Crate::Kind::folder, "Outer", {}, 0, 0 });
    const auto inner = *library->createCrate ({ 0, outer, Crate::Kind::folder, "Inner", {}, 0, 0 });
    const auto crate = *library->createCrate ({ 0, inner, Crate::Kind::crate, "Crate", {}, 0, 0 });

    CHECK_FALSE (library->updateCrate ({ outer, inner, Crate::Kind::folder, "Outer", {}, 0, 0 }));
    CHECK_FALSE (library->createCrate ({ 0, crate, Crate::Kind::crate, "In a crate", {}, 0, 0 }));
    CHECK_FALSE (library->createCrate ({ 0, 0, Crate::Kind::crate, "  ", {}, 0, 0 }));

    REQUIRE (library->removeCrate (outer));
    CHECK (library->crates().empty());
    library->undo();
    CHECK (library->crates().size() == 3);
}

TEST_CASE ("A locked grid stays when a track is analyzed again")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    const auto id = put (*library, { track ("A", "One", 120, "8A", 5) })[0];
    REQUIRE (library->setGrid (id, BeatGrid::steady (0.31, 120)));
    auto t = *library->find (id);
    t.gridIsLocked = true;
    REQUIRE (library->update (t));

    CHECK_FALSE (library->setAnalysis (id, analysisWith (121, "8A", 5)));
    CHECK_FALSE (library->setGrid (id, BeatGrid::steady (0.4, 120)));

    t.gridIsLocked = false;
    REQUIRE (library->update (t));
    CHECK_FALSE (library->setGrid (id, BeatGrid::fromAnchors ({ { 0, 0 }, { 1e18, 1 } })));
    t.gridIsLocked = true;
    REQUIRE (library->update (t));

    auto nearly = analysisWith (120, "9A", 8);
    nearly->grid = BeatGrid::steady (0.3105, 120);
    REQUIRE (library->setAnalysis (id, nearly));
    CHECK (library->find (id)->analysis->energy == 8);
    CHECK (library->find (id)->analysis->grid == BeatGrid::steady (0.31, 120));
}

TEST_CASE ("Files that were moved can be pointed to again")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    library->add ({ folder.write ("old/a.wav"), folder.write ("old/sub/b.wav"), folder.write ("older/c.wav") });
    std::filesystem::rename (folder.path / "old", folder.path / "new");

    CHECK (library->findMissing() == 2);
    CHECK (library->search ({ "missing=yes" }).total == 2);
    CHECK (library->relocateFolder (folder / "old/", folder / "new") == 2);
    CHECK (library->search ({ "missing=yes" }).total == 0);
    CHECK (library->findPath (folder / "new/sub/b.wav") != nullptr);
    CHECK (library->findPath (folder / "older/c.wav") != nullptr);

    const auto a = library->findPath (folder / "new/a.wav");
    CHECK_FALSE (library->relocate (a->id, folder / "nowhere.wav"));
    CHECK_FALSE (library->relocate (a->id, folder / "older/c.wav"));
    REQUIRE (library->relocate (a->id, folder.write ("elsewhere/a.wav")));
    library->undo();
    library->undo();
    CHECK (library->findPath (folder / "old/a.wav") != nullptr);
}

TEST_CASE ("Listeners hear about changes and can use the library")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    const auto id = put (*library, { track ("A", "One") })[0];
    std::vector<TrackId> heard;
    std::string title;
    const auto number = library->addListener ([&] (const std::vector<TrackId>& ids) { heard = ids; title = library->find (ids.at (0))->title; });

    auto t = *library->find (id);
    t.title = "Uno";
    REQUIRE (library->update (t));
    CHECK (heard == std::vector<TrackId> { id });
    CHECK (title == "Uno");

    heard.clear();
    REQUIRE (library->update (t));                          // nothing is different
    CHECK (heard.empty());
    library->removeListener (number);
    library->notePlayed ({ id, 5, 1, "" });
    CHECK (heard.empty());
}

TEST_CASE ("A listener that was removed isn't called any more, whatever other threads do")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    const auto id = put (*library, { track ("A", "One") })[0];
    std::atomic<bool> isDone { false };
    std::atomic<int> numWrong { 0 };
    std::thread player ([&] { for (int i = 1; ! isDone; ++i) library->notePlayed ({ id, i, 1, "" }); });

    for (int i = 0; i < 300; ++i)
    {
        std::atomic<bool> isAlive { true };
        const auto number = library->addListener ([&] (auto&) { std::this_thread::yield(); if (! isAlive) ++numWrong; });
        std::this_thread::yield();
        library->removeListener (number);
        isAlive = false;
    }
    isDone = true;
    player.join();
    CHECK (numWrong == 0);

    // One that removes itself doesn't wait for itself.
    int calls = 0, number = 0;
    number = library->addListener ([&] (auto&) { ++calls; library->removeListener (number); });
    library->notePlayed ({ id, 1, 1, "" });
    library->notePlayed ({ id, 1, 1, "" });
    CHECK (calls == 1);
}

TEST_CASE ("A file from an older version is brought up to date, with a copy of how it was")
{
    TemporaryFolder folder;
    const auto file = folder / "library.db";
    {
        auto old = connect (file);
        migrate (old, 1);
        old.exec ("INSERT INTO tracks VALUES (7, '/a.wav', 'Rooms', 'Mira Voss', '', '', '', '', 0, 0, 0, '', 0, 0, '', NULL, NULL, 0, 0, 0, 0, 0, 0, 1);"
                  "INSERT INTO plays VALUES (1, 7, 100, 60, 'Friday'), (2, 8, 200, 60, 'Friday')");
    }

    auto library = openLibrary (file);
    const auto history = library->history();
    REQUIRE (history.size() == 2);
    CHECK (history[1].artist == "Mira Voss");
    CHECK (history[1].title == "Rooms");
    CHECK (history[0].title.empty());

    auto numCopies = 0;
    for (auto& copy : std::filesystem::directory_iterator (folder.path / "Backups")) if (fromPath (copy.path()).find ("version 1") != std::string::npos) ++numCopies;
    CHECK (numCopies == 1);
}

TEST_CASE ("Damaged, foreign and newer files are refused in words")
{
    TemporaryFolder folder;
    const auto damaged = Library::open (folder.write ("damaged.db", std::string (5000, 'x')));
    REQUIRE_FALSE (damaged);
    CHECK (damaged.error().message.find ("Backups") != std::string::npos);

    {
        SQLite::Database newer (folder / "newer.db", SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        newer.exec ("PRAGMA user_version = 999");
    }
    const auto newer = Library::open (folder / "newer.db");
    REQUIRE_FALSE (newer);
    CHECK (newer.error().message.find ("newer version") != std::string::npos);
}

TEST_CASE ("A backup of each day that something changed is kept, up to a week")
{
    TemporaryFolder folder;
    const auto file = folder / "library.db";
    {
        auto library = openLibrary (file);
        put (*library, { track ("A", "One") });
    }

    const auto backups = folder.path / "Backups";
    const auto count = [&] { return std::distance (std::filesystem::directory_iterator (backups), std::filesystem::directory_iterator()); };
    std::filesystem::remove_all (backups);
    for (int day = 1; day <= 9; ++day) folder.write ("Backups/library 2020-01-0" + std::to_string (day) + ".spritzdjlibrary");
    folder.write ("Backups/other 2020-01-01.spritzdjlibrary");
    for (auto& old : std::filesystem::directory_iterator (backups))
        std::filesystem::last_write_time (old, std::filesystem::file_time_type::clock::now() - std::chrono::hours (48));

    { Backups made (file); made.finish(); }
    CHECK (count() == 7 + 1);
    CHECK (std::filesystem::exists (backups / "other 2020-01-01.spritzdjlibrary"));
    CHECK_FALSE (std::filesystem::exists (backups / "library 2020-01-03.spritzdjlibrary"));

    std::string newest;
    for (auto& entry : std::filesystem::directory_iterator (backups)) if (fileStem (fromPath (entry.path())).starts_with ("library 20") && ! fileStem (fromPath (entry.path())).starts_with ("library 2020")) newest = fromPath (entry.path());
    auto copy = openLibrary (newest);
    CHECK (copy->size() == 1);
}

TEST_CASE ("Many threads can read while others write")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    std::vector<Track> tracks;
    for (int i = 0; i < 500; ++i) tracks.push_back (track ("Artist " + std::to_string (i % 20), "Title " + std::to_string (i)));
    const auto ids = put (*library, tracks);

    std::atomic<bool> isDone { false };
    std::atomic<int> numWrong { 0 };
    std::vector<std::thread> threads;
    for (int reader = 0; reader < 3; ++reader)
        threads.emplace_back ([&]
        {
            while (! isDone)
            {
                const auto found = library->search ({ "artist=\"artist 7\"", {}, {}, SortBy::title, false, 0, 0 });
                if (found.total != 25) ++numWrong;
                for (auto& m : found.items) if (m.track->artist != "Artist 7") ++numWrong;
            }
        });
    std::vector<std::thread> writers;
    for (int writer = 0; writer < 2; ++writer)
        writers.emplace_back ([&, writer]
        {
            for (int i = writer; i < 300; i += 2)
            {
                auto t = *library->find (ids[(std::size_t) i]);
                t.title += " edited";
                if (! library->update (t)) ++numWrong;
                library->notePlayed ({ t.id, i, 1, "set" });
            }
        });
    for (auto& t : writers) t.join();
    isDone = true;
    for (auto& t : threads) t.join();

    CHECK (numWrong == 0);
    CHECK (library->search ({ "edited" }).total == 300);
    CHECK (library->history().size() == 300);
}
