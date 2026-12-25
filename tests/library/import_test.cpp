#include "LibraryTestTools.h"
#include "library/CueAlignment.h"
#include "library/import/RekordboxXml.h"
#include "library/import/XmlReader.h"
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace spritz;
using namespace spritz::library;
using namespace spritz::library::tests;
using Catch::Matchers::WithinAbs;

namespace
{
/** As in an address, where a drive letter comes after a slash. */
std::string percentEncoded (const std::string& path)
{
    std::string result = path.starts_with ('/') ? "" : "/";
    for (const auto c : path)
    {
        char text[4] {};
        std::snprintf (text, sizeof text, "%%%02X", (unsigned) (unsigned char) c);
        result += std::isalnum ((unsigned char) c) || c == '/' || c == '.' || c == '-' ? std::string (1, c) : std::string (text);
    }
    return result;
}

std::string rekordboxTrack (const std::string& id, const std::string& path, const std::string& attributes, const std::string& inside = {})
{
    return "<TRACK TrackID=\"" + id + "\" Location=\"file://localhost" + percentEncoded (path) + "\" " + attributes + ">" + inside + "</TRACK>\n";
}

std::string rekordboxFile (const std::string& tracks, const std::string& playlists)
{
    return "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<DJ_PLAYLISTS Version=\"1.0.0\"><PRODUCT Name=\"rekordbox\"/><COLLECTION Entries=\"9\">\n" + tracks
         + "</COLLECTION><PLAYLISTS><NODE Type=\"0\" Name=\"ROOT\" Count=\"1\">" + playlists + "</NODE></PLAYLISTS></DJ_PLAYLISTS>";
}
}

TEST_CASE ("A file from rekordbox 5 is read, and memory cues don't repeat hot cues")
{
    const auto collection = readRekordboxXml (dataFolder + "/rekordbox.xml");
    REQUIRE (collection);
    REQUIRE (collection->tracks.size() == 2);

    const auto& t = collection->tracks[0];
    CHECK (t.title == "Whatever You Do (Instrumental)");
    CHECK (t.artist == "The C.V.Q. Band");
    CHECK (t.path == "D:/Music/Collections/Performance/Lossy/Downloads/Various Artists/Club Meduse/Whatever You Do (Instrumental) - The C.V.Q. Band.mp3");
    CHECK (t.fileKey == "Cm");
    CHECK (t.fileBpm == 116.28);
    CHECK (t.seconds == 279);
    CHECK (t.addedAt == 1567468800);

    REQUIRE (t.cues.size() == 6);
    CHECK (t.cues[0] == Cue { Cue::mainCue, 0.198, 0, {}, 0 });
    CHECK (t.cues[1] == Cue { 0, 0.198, 0, {}, 0x28e214 });
    CHECK (t.cues[4].slot == 4);
    CHECK (t.cues[5].slot == 5);
    CHECK_THAT (t.cues[5].loopSeconds, WithinAbs (8.255, 1e-9));
    CHECK (t.cues[5].color == 0xff8c00);

    CHECK_THAT (t.fileGrid.secondsAt (0), WithinAbs (0.198, 1e-9));
    CHECK_THAT (t.fileGrid.bpm(), WithinAbs (116.28, 1e-6));
}

TEST_CASE ("Playlists from rekordbox keep their folders, order and repetitions")
{
    TemporaryFolder folder;
    const auto one = folder.write ("music/Ein St\xc3\xbc""ck +1 & co.wav"), two = folder.write ("music/two.wav");
    const auto xml = folder.write ("collection.xml", rekordboxFile (
        rekordboxTrack ("1", one, "Name=\"One\" Mix=\"Dub\" Rating=\"255\" Colour=\"0xFF007F\" PlayCount=\"7\" Comments=\"nice /* Peak / Vocal */\"")
        + rekordboxTrack ("2", two, "Name=\"Two &amp; &lt;more&gt;\" Rating=\"153\"")
        + rekordboxTrack ("3", folder / "music/gone.mp3", "Name=\"Gone\" TotalTime=\"300\""),
        "<NODE Type=\"0\" Name=\"Gigs\" Count=\"2\"><NODE Type=\"1\" Name=\"Friday\" KeyType=\"0\" Entries=\"4\"><TRACK Key=\"2\"/><TRACK Key=\"1\"/><TRACK Key=\"77\"/><TRACK Key=\"2\"/></NODE>"
        "<NODE Type=\"1\" Name=\"Empty\" KeyType=\"0\" Entries=\"0\"/></NODE>"
        "<NODE Type=\"1\" Name=\"By place\" KeyType=\"1\" Entries=\"1\"><TRACK Key=\"file://localhost" + percentEncoded (one) + "\"/></NODE>"));

    auto library = openLibrary (folder / "library.db");
    double last = 0;
    const auto report = importRekordboxXml (*library, xml, [&] (double done) { CHECK (done >= last); last = done; return true; });
    CHECK (report.added == 3);
    CHECK (report.missing == 1);
    CHECK (report.crates == 3);
    CHECK (report.problems.empty());
    CHECK (last == 1);

    const auto t = library->findPath (one);
    REQUIRE (t != nullptr);
    CHECK (t->title == "One (Dub)");
    CHECK (t->rating == 5);
    CHECK (t->color == 0xff007f);
    CHECK (t->playCount == 7);
    CHECK (t->comment == "nice");
    CHECK (t->tags == std::vector<std::string> { "Peak", "Vocal" });
    CHECK (library->findPath (two)->title == "Two & <more>");
    CHECK (library->findPath (two)->rating == 3);

    CrateId friday = 0;
    for (auto& c : library->crates()) if (c.name == "Friday") friday = c.id;
    CHECK (titles (library->tracksIn (friday)) == Titles { "Two & <more>", "One (Dub)", "Two & <more>" });
    CHECK (library->search ({ "crate='rekordbox/gigs/friday'" }).total == 2);
    CHECK (library->search ({ "crate='by place'" }).total == 1);

    // A file that has turned up in the meantime isn't missing any more.
    CHECK (library->search ({ "missing=yes" }).total == 1);
    folder.write ("music/gone.mp3");
    CHECK (importRekordboxXml (*library, xml).updated == 1);
    CHECK (library->search ({ "missing=yes" }).total == 0);

    // What a person changes here stays when the same file is imported again.
    auto edited = *t;
    edited.title = "Mine";
    REQUIRE (library->update (edited));
    REQUIRE (library->removeFromCrate (friday, { 0 }));
    const auto again = importRekordboxXml (*library, xml);
    CHECK (again.added == 0);
    CHECK (library->findPath (one)->title == "Mine");
    CHECK (library->tracksIn (friday).size() == 3);
    CHECK (library->crates().size() == 5);
}

TEST_CASE ("Tempo marks become a grid with bars where they are")
{
    TemporaryFolder folder;
    std::string marks;
    char text[120];
    // One for each beat, as rekordbox does for some tracks, starting with the third beat of a bar.
    for (int beat = 0; beat < 200; ++beat)
    {
        std::snprintf (text, sizeof text, "<TEMPO Inizio=\"%.3f\" Bpm=\"120.00\" Metro=\"4/4\" Battito=\"%d\"/>", 0.1 + beat * 0.5, (beat + 2) % 4 + 1);
        marks += text;
    }
    const auto xml = folder.write ("a.xml", rekordboxFile (
        rekordboxTrack ("1", "/a.mp3", "", marks)
        + rekordboxTrack ("2", "/b.mp3", "", "<TEMPO Inizio=\"20.5\" Bpm=\"100\" Metro=\"3/4\" Battito=\"1\"/><TEMPO Inizio=\"32.5\" Bpm=\"150\" Metro=\"3/4\" Battito=\"3\"/>")
        + rekordboxTrack ("3", "/c.mp3", "", "<TEMPO Inizio=\"1\" Bpm=\"0\" Battito=\"1\"/>"), ""));

    const auto collection = readRekordboxXml (xml);
    REQUIRE (collection);
    const auto& steady = collection->tracks[0].fileGrid;
    CHECK (steady.isSteady());
    CHECK_THAT (steady.secondsAt (0), WithinAbs (1.1, 1e-6));
    CHECK_THAT (steady.secondsAt (-2), WithinAbs (0.1, 1e-6));

    const auto& changing = collection->tracks[1].fileGrid;
    CHECK (changing.beatsPerBar == 3);
    CHECK_THAT (changing.secondsAt (0), WithinAbs (0.7, 1e-6));                     // the first one after 0
    CHECK_THAT (changing.bpmAt (changing.beatAt (25)), WithinAbs (100, 1e-6));
    CHECK_THAT (changing.bpmAt (changing.beatAt (60)), WithinAbs (150, 1e-6));
    CHECK_FALSE (collection->tracks[2].fileGrid.isValid());
}

TEST_CASE ("A damaged file from rekordbox gives what comes before the damage")
{
    TemporaryFolder folder;
    std::string tracks;
    for (int i = 0; i < 3000; ++i) tracks += rekordboxTrack (std::to_string (i), "/" + std::to_string (i) + ".mp3", "Name=\"Na\xc3\xafve \x01\xff " + std::to_string (i) + "\"");
    const auto whole = rekordboxFile (tracks, "");

    // Characters that XML doesn't allow are no reason to stop.
    const auto all = readRekordboxXml (folder.write ("whole.xml", whole));
    REQUIRE (all);
    CHECK (all->tracks.size() == 3000);
    CHECK (all->problems.empty());
    for (int i = 0; i < 3000; ++i) REQUIRE (all->tracks[(std::size_t) i].title == "Na\xc3\xafve ?? " + std::to_string (i));

    const auto cut = readRekordboxXml (folder.write ("cut.xml", whole.substr (0, whole.size() / 2)));
    REQUIRE (cut);
    CHECK (cut->tracks.size() > 1400);
    REQUIRE (cut->problems.size() == 1);
    CHECK (cut->problems[0].find ("damaged at line") != std::string::npos);

    CHECK_FALSE (readRekordboxXml (folder.write ("other.xml", "<html><body/></html>")));
    CHECK_FALSE (readRekordboxXml (folder / "nothing.xml"));
    CHECK_FALSE (readRekordboxXml (folder / "whole.xml", [] (double) { return false; }));
}

TEST_CASE ("A track whose file is elsewhere here is recognized")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    library->setTagReader ([] (const std::string&) -> Result<analysis::TagData> { analysis::TagData t; t.title = "Song"; t.seconds = 300.4; return t; });
    const auto here = folder.write ("here/song.mp3");
    library->add ({ here });

    const auto xml = folder.write ("a.xml", rekordboxFile (rekordboxTrack ("1", "/there/song.mp3", "Name=\"Other\" Genre=\"House\" TotalTime=\"300\""), ""));
    const auto report = importRekordboxXml (*library, xml);
    CHECK (report.added == 0);
    CHECK (report.updated == 1);
    CHECK (report.missing == 0);
    CHECK (library->size() == 1);
    CHECK (library->findPath (here)->title == "Song");
    CHECK (library->findPath (here)->genre == "House");
}

TEST_CASE ("Cues from a program with another idea of where an MP3 starts are moved once")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    const auto import = [&] (const std::string& path, double late)
    {
        auto t = track ("A", path);
        t.path = path;
        t.fileGrid = BeatGrid::steady (0.25 + late, 124);
        t.cues = { { 0, 10 + late, 0, {}, 0 } };
        return put (*library, { t })[0];
    };
    const auto cue = [&] (TrackId id) { return library->find (id)->cues.at (0).seconds; };

    const auto late = import ("/late.mp3", 0.026);
    REQUIRE (library->setAnalysis (late, analysisWith (124, "8A", 5)));
    CHECK_THAT (cue (late), WithinAbs (10, 1e-3));
    // Afterwards a person moves the grid, and the track is analyzed again.
    auto moved = analysisWith (124, "8A", 5);
    moved->grid = moved->grid.shiftedBy (0.02);
    REQUIRE (library->setAnalysis (late, moved));
    CHECK_THAT (cue (late), WithinAbs (10, 1e-3));

    // Formats without this problem, other tempos and doubtful grids are left alone.
    const auto wav = import ("/late.wav", 0.026);
    REQUIRE (library->setAnalysis (wav, analysisWith (124, "8A", 5)));
    CHECK_THAT (cue (wav), WithinAbs (10.026, 1e-9));

    const auto other = import ("/other.mp3", 0.026);
    REQUIRE (library->setAnalysis (other, analysisWith (126, "8A", 5)));
    CHECK_THAT (cue (other), WithinAbs (10.026, 1e-9));

    const auto wrong = import ("/wrong.mp3", 0.2);
    REQUIRE (library->setAnalysis (wrong, analysisWith (124, "8A", 5)));
    CHECK_THAT (cue (wrong), WithinAbs (10.2, 1e-9));

    CHECK_THAT (clockDifference (BeatGrid::steady (0.274, 62), BeatGrid::steady (0.25, 124), 300), WithinAbs (-0.024, 1e-6));
    CHECK (clockDifference (BeatGrid::steady (0.2505, 124), BeatGrid::steady (0.25, 124), 300) == 0);
}

TEST_CASE ("Playlists are read however their paths are written")
{
    TemporaryFolder folder;
    const auto a = folder.write ("music/a.wav"), b = folder.write ("music/100% b.wav"), c = folder.write ("lists/c d.wav"), e = folder.write ("music/\xc3\xa9.wav");
    const auto list = folder.write ("lists/Night.m3u8", "\xef\xbb\xbf#EXTM3U\r\n#EXTINF:215,Mira Voss - Rooms\r\n" + a + "\r\n\r\n#EXTVLCOPT:x\r\n..\\music\\100% b.wav\r\nfile://"
                                                         + percentEncoded (c) + "\r\nc%20d.wav\r\n../music/gone.mp3\r\n");
    auto library = openLibrary (folder / "library.db");
    const auto report = importPlaylist (*library, list);
    CHECK (report.added == 4);
    CHECK (report.missing == 1);
    CHECK (library->findPath (a)->title == "Rooms");
    CHECK (library->findPath (a)->artist == "Mira Voss");
    CHECK (library->findPath (a)->seconds == 215);

    REQUIRE (library->crates().size() == 1);
    const auto night = library->crates()[0];
    CHECK (night.name == "Night");
    CHECK (titles (library->tracksIn (night.id)) == Titles { "Rooms", "100% b", "c d", "c d", "gone" });

    // Without UTF-8 it is what Windows used to write.
    importPlaylist (*library, folder.write ("lists/Old.m3u", "../music/\xe9.wav\n"));
    CHECK (library->findPath (e) != nullptr);

    // Out and in again.
    REQUIRE (exportPlaylist (*library, night.id, folder / "Copy.m3u8"));
    auto other = openLibrary (folder / "other.db");
    CHECK (importPlaylist (*other, folder / "Copy.m3u8").added == 4);
    CHECK (titles (other->tracksIn (other->crates()[0].id)) == Titles { "Rooms", "100% b", "c d", "c d", "gone" });
    CHECK_FALSE (exportPlaylist (*library, 999, folder / "x.m3u8"));
    CHECK_FALSE (exportPlaylist (*library, night.id, folder / "no/such/folder/x.m3u8"));
    CHECK (importPlaylist (*library, folder / "nothing.m3u").problems.size() == 1);
}

TEST_CASE ("Numbers of other programs are read up to where they end, in every language")
{
    CHECK (toReal ("128.50") == 128.5);
    CHECK (toReal ("128bpm") == 128);
    CHECK (toReal (" -2.5e2x") == -250);
    CHECK (toReal ("7e") == 7);
    CHECK (toReal (".5") == 0.5);
    CHECK (toReal ("bad", 3) == 3);
    CHECK (toReal ("1e999", 3) == 3);
    CHECK (toReal ("nan", 3) == 3);
    CHECK (toInt ("99999999999999999999", 3) == 3);
}
