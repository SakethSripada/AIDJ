#include "LibraryTestTools.h"
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <random>

/** Times what has to be fast with a large library. Not part of the tests, because it depends on the machine. */
using namespace spritz;
using namespace spritz::library;
using namespace spritz::library::tests;

namespace
{
/** Of the processor, so that other programs don't count. With several threads it is the sum of them. */
template <class Work>
double milliseconds (int times, const Work& work)
{
    const auto start = std::clock();
    for (int i = 0; i < times; ++i) work();
    return 1000.0 * (double) (std::clock() - start) / CLOCKS_PER_SEC / times;
}

std::string words (std::mt19937& random, int count)
{
    static const std::vector<std::string> known { "Deep", "Night", "Rooms", "Halcyon", "Slow", "Light", "Undertow", "Mira", "Voss", "Oru", "Sable", "Caf\xc3\xa9",
                                                  "Mix", "Extended", "Dub", "Echo", "Window", "Train", "Gold", "Sirens", "Mono", "River", "Glass", "Signal" };
    std::string text;
    for (int i = 0; i < count; ++i) text += (i > 0 ? " " : "") + known[random() % known.size()];
    return text;
}
}

int main (int argc, char** argv)
{
    const auto numTracks = argc > 1 ? std::atoi (argv[1]) : 50000;
    TemporaryFolder folder;
    const auto file = folder / "library.db";
    std::mt19937 random (1);
    CrateId crate = 0;
    TrackId some = 0;

    {
        auto library = openLibrary (file);
        Collection collection;
        for (int i = 0; i < numTracks; ++i)
        {
            Track t;
            t.path = "/music/" + std::to_string (random() % 1000) + "/" + std::to_string (i) + ".mp3";
            t.title = words (random, 3) + " " + std::to_string (i);
            t.artist = words (random, 2);
            t.album = words (random, 2);
            t.genre = words (random, 1);
            t.comment = words (random, 5);
            t.cues.assign (4, { 0, 12, 0, "Cue", 0 });

            auto a = analysisWith (80 + random() % 100, "8A", 1 + (float) (random() % 90) / 10, 180);
            a->key = Key { (int) (random() % 12), random() % 2 == 0 };
            a->barEnergy.assign (180, 5);
            a->stemActivity.assign (180, { 1, 1, 1, 1 });
            a->sections.assign (9, {});
            a->phrases.assign (22, 8);
            a->vocals.assign (12, { 0, 8 });
            t.analysis = a;
            collection.tracks.push_back (std::move (t));
        }
        std::printf ("importing %d tracks  %8.1f ms\n", numTracks, milliseconds (1, [&] { library->merge (collection); }));
        crate = *library->createCrate ({ 0, 0, Crate::Kind::smart, "Smart", "bpm=120..128 energy>=6", 0, 0 });
        some = library->search ({ "", {}, {}, SortBy::added, false, 1, 0 }).items[0].track->id;
    }

    std::shared_ptr<Library> library;
    std::printf ("opening            %8.1f ms\n", milliseconds (1, [&] { library = openLibrary (file); }));

    const auto time = [&] (const char* name, const Query& query)
    {
        int total = 0;
        const auto taken = milliseconds (20, [&] { total = library->search (query).total; });
        std::printf ("%-42s %8.2f ms  %d found\n", name, taken, total);
    };
    std::printf ("first sort by title %7.1f ms\n", milliseconds (1, [&] { (void) library->search ({ "", {}, {}, SortBy::title, false, 100, 0 }); }));
    time ("everything by title", { "" });
    time ("everything by title, 100", { "", {}, {}, SortBy::title, false, 100, 0 });
    time ("halcyon", { "halcyon" });
    time ("cafe night 77", { "cafe night 77" });
    time ("artist=mira bpm=120..128 key~8A", { "artist=mira bpm=120..128 key~8A" });
    time ("smart crate", { "", crate });
    time ("best 12 that follow, bpm=120..128", { "bpm=120..128", {}, some, SortBy::fit, false, 12, 0 });
    time ("best 12 of all that follow", { "", {}, some, SortBy::fit, false, 12, 0 });

    auto t = *library->find (some);
    std::printf ("one edit           %8.2f ms\n", milliseconds (50, [&] { t.rating = t.rating % 5 + 1; (void) library->update (t); }));
    std::printf ("one play           %8.2f ms\n", milliseconds (50, [&] { library->notePlayed ({ some, 1, 1, "" }); }));

    for (int i = 0; i < 10000; ++i) folder.write ("files/" + std::to_string (i % 100) + "/" + std::to_string (i) + ".mp3");
    std::printf ("adding 10000 files %8.1f ms\n", milliseconds (1, [&] { library->rescan (folder / "files"); }));
    std::printf ("looking again      %8.1f ms\n", milliseconds (1, [&] { library->rescan (folder / "files"); }));
    std::filesystem::rename (folder.path / "files", folder.path / "moved");
    std::printf ("after moving them  %8.1f ms\n", milliseconds (1, [&] { library->rescan (folder / "files"); library->findMissing(); library->rescan (folder / "moved"); }));
}
