#include "MixMaker.h"
#include "TestMusic.h"
#include "critic/Suggest.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <random>

/** evaluate [number of pairs] [folder for sound]
    Compares the best suggestion for random pairs with the middle one of all candidates that the rules allow, and
    with a crossfade from the last 16 bars into the first 16. Writes the sound for tools that know nothing of the critic. */
namespace
{
using namespace spritz;
using namespace spritz::critic;

struct Version { std::string name; plan::SetPlan plan; };

plan::SetPlan planOf (TrackId from, TrackId to, plan::Mix mix, double ratio, int semitones)
{
    plan::SetPlan plan;
    plan::Item a, b;
    a.id = 1; a.track = from;
    b.id = 2; b.track = to; b.tempoRatio = ratio; b.semitones = semitones;
    mix.id = 3; mix.from = 1; mix.to = 2;
    plan.items = { a, b };
    plan.mixes = { std::move (mix) };
    plan.nextId = 4;
    return plan;
}

/** Mono at half the rate, which is enough to measure with. */
void write (const std::string& path, const engine::RenderResult::Stereo& sound)
{
    std::ofstream out (path, std::ios::binary);
    std::vector<std::int16_t> samples;
    for (std::size_t i = 0; i + 1 < sound[0].size(); i += 2)
        samples.push_back ((std::int16_t) std::clamp ((sound[0][i] + sound[0][i + 1] + sound[1][i] + sound[1][i + 1]) * 8191.0f, -32767.0f, 32767.0f));
    out.write ((const char*) samples.data(), (std::streamsize) (samples.size() * 2));
}
}

int main (int argc, char** argv)
{
    const int pairs = argc > 1 ? std::atoi (argv[1]) : 40;
    const std::string folder = argc > 2 ? argv[2] : "";
    const critic::test::TestMusic music (critic::test::musicFolder());
    const auto sources = music.sources();
    std::minstd_rand random (20261224);

    int beatsMedian = 0, beatsNaive = 0, done = 0;
    std::ofstream list;
    if (! folder.empty()) list.open (folder + "/list.tsv");

    for (int i = 0; i < pairs; ++i)
    {
        const auto count = (unsigned) music.names().size();
        const auto a = (TrackId) (random() / 7 % count) + 1;
        auto b = (TrackId) (random() / 7 % count) + 1;
        if (a == b) b = b % count + 1;

        SuggestRequest request;
        request.to = b;
        request.from = 1;
        plan::Item item;
        item.id = 1;
        item.track = a;
        request.plan.items = { item };
        request.plan.nextId = 2;

        const auto start = std::chrono::steady_clock::now();
        const auto found = suggest (request, sources);
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        if (! found || found->empty()) { std::printf ("%s > %s: %s\n", music.names()[(std::size_t) a - 1].c_str(), music.names()[(std::size_t) b - 1].c_str(), found ? "nothing" : found.error().message.c_str()); continue; }

        // All that the rules allow, in their order; the middle one of them.
        auto wide = request;
        wide.renders = 0;
        wide.count = 20;
        std::vector<Suggested> all;
        for (const auto& style : plan::styles())
        {
            wide.style = style.name;
            if (const auto some = suggest (wide, sources)) all.insert (all.end(), some->begin(), some->end());
        }
        std::sort (all.begin(), all.end(), [] (auto& x, auto& y) { return x.score > y.score; });

        std::vector<Version> versions { { "best", planOf (a, b, found->front().mix, found->front().tempoRatio, found->front().semitones) } };
        if (! all.empty()) versions.push_back ({ "median", planOf (a, b, all[all.size() / 2].mix, all[all.size() / 2].tempoRatio, all[all.size() / 2].semitones) });

        plan::Mix naive;
        naive.atBar = music.find (a)->analysis->bars - 16;
        naive.bars = 16;
        naive.switchBar = 8;
        naive.outLanes.push_back (*plan::parseLane ("vol", "0 1-17:off"));
        naive.inLanes.push_back (*plan::parseLane ("vol", "off 1-17:0"));
        versions.push_back ({ "naive", planOf (a, b, naive, 1, 0) });

        std::printf ("%s > %s  (%zu suggestions, %.1f s)\n", music.names()[(std::size_t) a - 1].c_str(), music.names()[(std::size_t) b - 1].c_str(), found->size(), seconds);
        for (const auto& s : *found) std::printf ("    %3.0f %-14s at %g in %g, %g bars: %s\n", s.score, s.mix.style.c_str(), s.mix.atBar + 1, s.mix.inBar + 1, s.mix.bars, s.reason.c_str());

        std::vector<float> scores;
        for (const auto& v : versions)
        {
            AuditionRequest listen { v.plan, 3, 8, ! folder.empty() };
            const auto heard = audition (listen, sources);
            if (! heard) { std::printf ("    %s: %s\n", v.name.c_str(), heard.error().message.c_str()); scores.push_back (-1); continue; }
            scores.push_back (heard->report.score);
            std::string problems;
            for (const auto& f : heard->report.findings) if (f.level != Finding::Level::fine) problems += (f.level == Finding::Level::fault ? " FAULT " : " warning ") + f.id;
            std::printf ("  %-7s %3.0f %s%s\n", v.name.c_str(), heard->report.score, v.plan.mixes[0].style.c_str(), problems.c_str());

            if (folder.empty()) continue;
            const auto name = std::to_string (i) + "-" + v.name;
            const auto& mix = v.plan.mixes[0];
            const auto* place = heard->timeline->findMix (3);
            write (folder + "/" + name + ".master", heard->audio.master);
            for (std::size_t d = 0; d < 2; ++d) write (folder + "/" + name + (d == 0 ? ".out" : ".in"), heard->audio.decks[d][0].empty() ? engine::RenderResult::Stereo { std::vector<float> (heard->audio.master[0].size()), std::vector<float> (heard->audio.master[0].size()) } : heard->audio.decks[d]);
            list << i << '\t' << v.name << '\t' << music.names()[(std::size_t) a - 1] << '\t' << music.names()[(std::size_t) b - 1] << '\t' << (mix.style.empty() ? "-" : mix.style) << '\t' << mix.atBar << '\t' << mix.inBar << '\t' << mix.bars << '\t' << mix.switchBar << '\t'
                 << (double) (place->start - heard->audio.from) / 44100 << '\t' << (double) (place->switchFrame - heard->audio.from) / 44100 << '\t' << (double) (place->end - heard->audio.from) / 44100 << '\t' << heard->report.score << std::endl;
        }

        ++done;
        if (scores.size() == 3) { beatsMedian += scores[0] > scores[1]; beatsNaive += scores[0] > scores[2]; }
        std::fflush (stdout);
    }

    std::printf ("%d pairs; the best suggestion beats the median candidate in %d and the plain crossfade in %d\n", done, beatsMedian, beatsNaive);
}
