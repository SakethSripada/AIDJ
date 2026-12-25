#include "LibraryTestTools.h"

using namespace spritz;
using namespace spritz::library;
using namespace spritz::library::tests;

namespace
{
Track with (double bpm, const char* key, float energy, const std::string& artist = "Somebody", const std::string& title = "Something")
{
    static TrackId next = 0;
    auto t = track (artist, title, bpm, key, energy);
    t.id = ++next;
    return t;
}

Track singing (Track t, double startBar, double endBar)
{
    auto a = std::make_shared<TrackAnalysis> (*t.analysis);
    a->vocals = { { startBar * 4, endBar * 4 } };
    t.analysis = a;
    return t;
}

bool contains (const std::string& text, const std::string& part)    { return text.find (part) != std::string::npos; }
}

TEST_CASE ("The closer a track is, the better it fits")
{
    const auto current = with (124, "8A", 6, "Current");
    const auto score = [&] (const Track& next) { return fitBetween (current, next).score; };

    const auto best = score (with (124, "8A", 6.5f));
    CHECK (best > 95);
    CHECK (best <= 100);
    CHECK (score (with (126, "8A", 6.5f)) < best);
    CHECK (score (with (126, "8A", 6.5f)) > score (with (131, "8A", 6.5f)));
    CHECK (score (with (131, "8A", 6.5f)) > score (with (140, "8A", 6.5f)));
    CHECK (score (with (124, "9A", 6.5f)) > score (with (124, "3A", 6.5f)));          // a fifth, a semitone
    CHECK (score (with (124, "8B", 6.5f)) > score (with (124, "11A", 6.5f)));
    CHECK (score (with (124, "3A", 6.5f)) > score (with (124, "11A", 6.5f)));         // one can be shifted by a semitone
    CHECK (score (with (124, "8A", 7)) > score (with (124, "8A", 5)));                // up rather than down
    CHECK (score (with (124, "8A", 5)) > score (with (124, "8A", 2)));
    CHECK (score (with (140, "2B", 1)) < 35);
}

TEST_CASE ("Half and double tempo fit, though not as well")
{
    const auto current = with (87, "8A", 6, "Current");
    const auto doubled = fitBetween (current, with (174, "8A", 6));
    CHECK (doubled.score > 75);
    CHECK (doubled.score < fitBetween (current, with (87, "8A", 6)).score);
    CHECK (contains (doubled.reason, "half tempo"));
    CHECK (contains (fitBetween (with (174, "8A", 6), current).reason, "double tempo"));
    CHECK (fitBetween (current, with (128, "8A", 6)).score < 45);
}

TEST_CASE ("The same track, another version and the same artist aren't wanted next")
{
    const auto current = with (124, "8A", 6, "Mira Voss", "Rooms");
    CHECK (fitBetween (current, current).score == 0);
    CHECK (fitBetween (current, current).reason == "the same track");

    const auto version = fitBetween (current, with (124, "8A", 6, "Mira Voss", "Rooms (Dub Mix)"));
    const auto artist = fitBetween (current, with (124, "8A", 6, "MIRA VOSS", "Windows"));
    const auto other = fitBetween (current, with (124, "8A", 6, "Oru", "Rooms"));
    CHECK (version.score < 35);
    CHECK (contains (version.reason, "another version"));
    CHECK (artist.score < other.score - 10);
    CHECK (contains (artist.reason, "same artist"));
}

TEST_CASE ("Vocals over vocals cost, and a long start without them is mentioned")
{
    const auto current = singing (with (124, "8A", 6, "Current"), 90, 126);
    const auto clash = fitBetween (current, singing (with (124, "8A", 6), 0, 40));
    const auto later = fitBetween (current, singing (with (124, "8A", 6), 48, 90));
    CHECK (clash.score < later.score - 15);
    CHECK (contains (clash.reason, "vocals over vocals"));
    CHECK (contains (later.reason, "no vocals before bar 49"));
}

TEST_CASE ("Reasons are short and say how to make keys match")
{
    const auto current = with (124, "8A", 6, "Current");
    CHECK (fitBetween (current, with (124, "8A", 6)).reason.starts_with ("same key"));
    CHECK (contains (fitBetween (current, with (124, "3A", 6)).reason, "key a semitone apart (-1 matches)"));
    CHECK (contains (fitBetween (current, with (128, "8A", 7)).reason, "3% faster"));
    CHECK (contains (fitBetween (current, with (128, "8A", 8)).reason, "energy +2"));
    CHECK (fitBetween (current, with (140, "11B", 1, "Somebody", "Else")).reason.size() < 120);

    Track unknown;
    unknown.path = "/x.mp3";
    const auto fit = fitBetween (current, unknown);
    CHECK (fit.score > 20);
    CHECK (contains (fit.reason, "not analyzed yet"));
}

TEST_CASE ("What follows is the best first, without what was just heard")
{
    TemporaryFolder folder;
    auto library = openLibrary (folder / "library.db");
    const auto ids = put (*library, { track ("Current", "Now", 124, "8A", 6), track ("A", "Best", 124, "8A", 6.5f), track ("B", "Good", 126, "9A", 6.5f),
                                      track ("C", "Bad", 150, "2B", 1), track ("D", "Heard", 124, "8A", 6.5f) });
    library->notePlayed ({ ids[4], std::chrono::duration_cast<std::chrono::seconds> (std::chrono::system_clock::now().time_since_epoch()).count() - 1800, 200, "" });

    // put() makes tracks without files, which would all count as missing.
    for (auto& file : { "Current - Now", "A - Best", "B - Good", "C - Bad", "D - Heard" })
        REQUIRE (library->relocate (library->findPath ("/music/" + std::string (file) + ".mp3")->id, folder.write (std::string (file) + ".mp3")));

    const auto next = library->search ({ "", {}, ids[0], SortBy::fit, false, 0, 0 });
    CHECK (titles (next) == Titles { "Best", "Good", "Bad", "Heard", "Now" });
    CHECK (next.items[0].fit > 95);
    CHECK (next.items[0].reason.starts_with ("same key"));
    CHECK (contains (next.items[3].reason, "played 30 minutes ago"));
}
