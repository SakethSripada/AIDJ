#pragma once

#include "analysis/Analyzer.h"
#include "library/Files.h"
#include "library/Library.h"
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <fstream>

namespace spritz::library::tests
{
inline const std::string dataFolder = LIBRARY_TEST_DATA;

/** A folder that is gone after the test. */
class TemporaryFolder
{
public:
    TemporaryFolder()
    {
        static std::atomic<int> number { 0 };
        const auto unique = std::to_string (std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string (++number);
        path = std::filesystem::temp_directory_path() / ("spritz-library-" + unique);
        std::filesystem::create_directories (path);
    }

    ~TemporaryFolder()
    {
        std::error_code ignored;
        std::filesystem::remove_all (path, ignored);
    }

    std::string operator/ (const std::string& name) const { return fromPath (path / toPath (name)); }

    std::string write (const std::string& name, const std::string& content = "sound") const
    {
        const auto file = path / toPath (name);
        std::filesystem::create_directories (file.parent_path());
        std::ofstream (file, std::ios::binary) << content;
        return fromPath (file);
    }

    std::filesystem::path path;
};

inline std::string contentOf (const std::string& file)
{
    std::ifstream stream (toPath (file), std::ios::binary);
    return { std::istreambuf_iterator<char> (stream), {} };
}

inline std::shared_ptr<Library> openLibrary (const std::string& file)
{
    auto library = Library::open (file);
    if (! library) FAIL (library.error().message);
    return *library;
}

inline std::shared_ptr<TrackAnalysis> analysisWith (double bpm, const char* key, float energy, int bars = 128)
{
    auto a = std::make_shared<TrackAnalysis>();
    a->grid = BeatGrid::steady (0.25, bpm);
    a->gridConfidence = 0.95f;
    a->key = Key::parse (key);
    a->keyConfidence = 0.9f;
    a->energy = energy;
    a->bars = bars;
    a->seconds = a->grid.secondsAt (bars * 4) + 1;
    a->audibleEnd = a->seconds;
    return a;
}

/** Puts tracks in without files behind them, which is all that searching needs. */
inline std::vector<TrackId> put (Library& library, const std::vector<Track>& tracks)
{
    Collection collection;
    collection.tracks = tracks;
    library.merge (collection);

    std::vector<TrackId> ids;
    for (auto& t : tracks)
    {
        const auto found = library.findPath (t.path);
        REQUIRE (found != nullptr);
        if (t.analysis != nullptr) REQUIRE (library.setAnalysis (found->id, t.analysis));
        ids.push_back (found->id);
    }
    return ids;
}

inline Track track (const std::string& artist, const std::string& title, double bpm = 0, const char* key = "", float energy = 0)
{
    Track t;
    t.path = "/music/" + artist + " - " + title + ".mp3";
    t.artist = artist;
    t.title = title;
    if (bpm > 0) t.analysis = analysisWith (bpm, key, energy);
    return t;
}

inline std::vector<std::string> titles (const Matches& matches)
{
    std::vector<std::string> result;
    for (auto& m : matches.items) result.push_back (m.track->title);
    return result;
}

inline std::vector<std::string> titles (const std::vector<TrackRef>& tracks)
{
    std::vector<std::string> result;
    for (auto& t : tracks) result.push_back (t->title);
    return result;
}

using Titles = std::vector<std::string>;
}
