#include "Party.h"
#include "Distributions.h"
#include "library/Files.h"
#include <atomic>
#include <chrono>
#include <fstream>

namespace spritz::autopilot::test
{
Track invent (const Sketch& s)
{
    auto a = std::make_shared<TrackAnalysis>();
    a->grid = BeatGrid::steady (0.25, s.bpm);
    a->gridConfidence = 0.95f;
    a->key = Key::parse (s.key);
    a->keyConfidence = 0.9f;
    a->truePeak = -1;
    a->energy = s.energy;
    a->bars = s.bars;
    a->audibleEnd = a->grid.secondsAt (s.bars * 4);
    a->seconds = a->audibleEnd + 1;
    a->vocals = s.vocals;

    using Kind = Section::Kind;
    const int middle = s.bars / 2 / 8 * 8, outro = s.bars - 16;
    const auto section = [&] (Kind kind, int from, int to, float below, bool drums)
    {
        if (to > from) a->sections.push_back ({ kind, from, to - from, std::max (1.0f, s.energy - below), drums, drums, false, 0.9f });
    };
    section (Kind::intro, 0, 16, 2, true);
    section (Kind::verse, 16, 32, 1, true);
    section (Kind::drop, 32, middle - 8, 0, true);
    section (Kind::breakdown, middle - 8, middle + 8, 3, false);
    section (Kind::drop, middle + 8, outro, 0, true);
    section (Kind::outro, outro, s.bars, 2, true);
    for (int bar = 0; bar < s.bars; bar += 8) a->phrases.push_back (bar);

    Track t;
    t.path = s.artist + " - " + s.title + ".flac";              // in the folder of the party
    t.artist = s.artist;
    t.title = s.title;
    t.seconds = a->seconds;
    t.analysis = std::move (a);
    return t;
}

Party::Party (const std::vector<Track>& tracks, Autopilot::Suggester suggester)
{
    static std::atomic<int> number { 0 };
    const auto unique = std::to_string (std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string (++number);
    folder = std::filesystem::temp_directory_path() / ("spritz-autopilot-" + unique);
    std::filesystem::create_directories (folder);

    auto opened = library::Library::open ((folder / "library.db").string());
    if (! opened) FAIL (opened.error().message);
    library = *opened;

    library::Collection all;
    all.tracks = tracks;
    for (auto& t : all.tracks)
    {
        // The library marks tracks whose file isn't there.
        t.path = library::fromPath (folder / t.path);
        std::ofstream (library::toPath (t.path)) << "sound";
    }
    library->merge (all);
    for (auto& t : all.tracks)
    {
        const auto found = library->findPath (t.path);
        REQUIRE (found != nullptr);
        ids.push_back (found->id);
        if (t.analysis != nullptr) REQUIRE (library->setAnalysis (found->id, t.analysis));
    }

    autopilot = std::make_unique<Autopilot> (*library, sources(), std::move (suggester));
}

Party::~Party()
{
    autopilot.reset();
    library.reset();
    std::error_code ignored;
    std::filesystem::remove_all (folder, ignored);
}

Result<std::vector<critic::Suggested>> Party::nothingToSuggest (const critic::SuggestRequest&, const critic::Sources&, const std::function<bool (double)>&)
{
    return std::vector<critic::Suggested> {};
}

Step Party::playOn (const Wish& wish, double earliestBar)
{
    auto step = autopilot->next (plan, wish, earliestBar, 0);
    if (! step) FAIL (step.error().message);

    if (! plan.items.empty()) plan.mixes.push_back (step->mix);
    plan.items.push_back (step->item);
    plan.nextId += 2;
    return *step;
}

void Party::playFor (double hours, const Wish& wish)
{
    double end = plan.items.empty() ? 0 : (double) timeline().end / 44100 / 3600;
    const double until = end + hours;

    while (end < until)
    {
        playOn (wish);
        const double now = (double) timeline().end / 44100 / 3600;
        REQUIRE (now > end - 0.2);
        REQUIRE (plan.items.size() < 1000);
        end = now;
    }
}

plan::Timeline Party::timeline() const
{
    const auto compiled = plan::compile (plan, *library, {});
    if (! compiled) FAIL (compiled.error().message);
    return *compiled->timeline;
}

const Track& Party::at (std::size_t place) const        { return *library->find (plan.items.at (place).track); }

std::vector<double> stays (const plan::Timeline& t)
{
    std::vector<double> result;
    for (std::size_t i = 1; i < t.mixes.size(); ++i) result.push_back ((double) (t.mixes[i].switchFrame - t.mixes[i - 1].switchFrame) / 44100 / 60);
    return result;
}

std::vector<Track> collection (int count, std::uint32_t seed, double slowest, double fastest)
{
    static const std::vector<std::string> words { "Paper", "Harbor", "Velvet", "Signal", "Copper", "Meadow", "Static", "Ember", "Glass", "Orbit" };
    std::mt19937 random (seed);
    std::vector<Track> tracks;

    for (int i = 0; i < count; ++i)
    {
        const auto word = [&] { return words[(std::size_t) spritz::test::between (random, 0, 9)]; };
        Sketch s { "Artist " + std::to_string (spritz::test::between (random, 0, count / 4)), word() + " " + word() + " " + std::to_string (i) };
        s.bpm = std::round (spritz::test::between (random, (float) slowest, (float) fastest));
        s.key = Key { spritz::test::between (random, 0, 11), spritz::test::between (random, 0, 3) > 0 }.name();
        s.energy = spritz::test::between (random, 3.0f, 9.5f);
        s.bars = 96 + 8 * spritz::test::between (random, 0, 14);
        for (int bar = 32; bar < s.bars - 24; bar += 16)
            if (spritz::test::between (random, 0, 2) == 0) s.vocals.push_back ({ bar * 4.0, bar * 4.0 + 28 });
        tracks.push_back (invent (s));
    }

    return tracks;
}
}
