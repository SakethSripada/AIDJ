#include "../../critic/TestMusic.h"
#include "autopilot/Autopilot.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "engine/Engine.h"
#include "engine/mixer/Mixer.h"
#include "plan/Compile.h"
#include "plan/Notation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>

/** Lets the autopilot play the test music for a while and looks at what comes out: silence, level, whether the
    beats are where the plan has them, also at the end, and what the critic says about each mix.

    hour [minutes] [seconds of listening per mix] [file for the sound, 16-bit WAV] */
using namespace spritz;

namespace
{
constexpr double rate = 44100;

/** Tracks are only in memory while they are read. A whole set of them would be some gigabytes. */
class Borrowed final : public PcmAsset
{
public:
    Borrowed (const critic::test::TestMusic& m, TrackId t) : music (m), track (t), length (sound()->frames()), count (sound()->stems()) {}

    Frame frames() const override       { return length; }
    int stems() const override          { return count; }
    bool read (int stem, Frame start, std::span<float> l, std::span<float> r) const noexcept override { return sound()->read (stem, start, l, r); }

private:
    AssetRef sound() const              { return music.sound (track); }

    const critic::test::TestMusic& music;
    TrackId track;
    Frame length;
    int count;
};

/** The library numbers tracks itself, so it is asked where the plan's tracks come from. */
struct Records final : TrackSource
{
    explicit Records (const std::string& folder) : music (folder)
    {
        file = std::filesystem::temp_directory_path() / "spritz-autopilot-hour.db";
        std::filesystem::remove (file);
        library = *library::Library::open (file.string());
        library::Collection all;
        for (auto& name : music.names()) all.tracks.push_back (*music.find (music.id (name)));
        library->merge (all);
        for (auto& t : all.tracks)
        {
            const auto id = library->findPath (t.path)->id;
            (void) library->setAnalysis (id, t.analysis);
            (void) library->setHasStems (id, true);
            numbers[id] = t.id;
        }
    }

    TrackRef find (TrackId id) const override                   { return library->find (id); }
    AssetRef sound (TrackId id) const
    {
        auto& s = sounds[id];
        if (s == nullptr) s = std::make_shared<Borrowed> (music, numbers.at (id));
        return s;
    }

    critic::test::TestMusic music;
    std::filesystem::path file;
    std::shared_ptr<library::Library> library;
    std::map<TrackId, TrackId> numbers;
    mutable std::map<TrackId, AssetRef> sounds;
};

/** How strong everything below 100 Hz is, millisecond by millisecond. That is where the kicks are. */
struct LowEnd
{
    static constexpr int step = 44;

    void add (float l, float r)
    {
        once += 0.0141f * (0.5f * (l + r) - once);
        twice += 0.0141f * (once - twice);
        sum += twice * twice;
        if (++count % step == 0) { levels.push_back (sum); sum = 0; }
    }

    float once = 0, twice = 0, sum = 0;
    Frame count = 0;
    std::vector<float> levels;
};

/** What is wanted to be known of the finished sound, second by second. */
struct Listener
{
    Listener() { meter.prepare (rate); }

    void add (const float* l, const float* r, int frames)
    {
        meter.process (l, r, frames);
        for (int i = 0; i < frames; ++i)
        {
            const float level = std::max (std::abs (l[i]), std::abs (r[i]));
            peak = std::max (peak, level);
            quiet = level < 0.001f ? quiet + 1 : 0;
            longestQuiet = std::max (longestQuiet, quiet);

            low.add (l[i], r[i]);
            ++position;
            if (position % (Frame) rate == 0) loudness.push_back (meter.shortTerm());
        }
    }

    dsp::LoudnessMeter meter;
    Frame position = 0, quiet = 0, longestQuiet = 0;
    float peak = 0;
    LowEnd low;
    std::vector<float> loudness;
};

/** The average rise of the low end around some moments, from 50 ms before to 150 ms after them. */
std::array<double, 200> attackAround (const std::vector<float>& levels, const std::vector<double>& frames)
{
    std::array<double, 200> rise {};
    for (const double f : frames)
        for (std::size_t i = 0; i < rise.size(); ++i)
        {
            const auto at = (std::ptrdiff_t) std::lround (f / LowEnd::step) - 50 + (std::ptrdiff_t) i;
            if (at >= 4 && at < (std::ptrdiff_t) levels.size()) rise[i] += std::max (0.0f, levels[(std::size_t) at] - levels[(std::size_t) at - 4]);
        }
    return rise;
}

/** How many milliseconds later the kicks come in the set than in the recording, both seen from the grid. */
int delayBetween (const std::array<double, 200>& recording, const std::array<double, 200>& set)
{
    double most = -1;
    int delay = 0;
    for (int lag = -40; lag <= 40; ++lag)
    {
        double product = 0;
        for (int i = 40; i < 160; ++i) product += recording[(std::size_t) i] * set[(std::size_t) (i + lag)];
        if (product > most) { most = product; delay = lag; }
    }
    return delay;
}

/** The low end of a recording. */
std::vector<float> lowEndOf (const PcmAsset& sound)
{
    LowEnd low;
    std::array<std::vector<float>, 2> part { std::vector<float> (4096), std::vector<float> (4096) }, sum = part;
    for (Frame at = 0; at < sound.frames(); at += 4096)
    {
        for (auto& c : sum) std::fill (c.begin(), c.end(), 0.0f);
        for (int stem = 0; stem < sound.stems(); ++stem)
        {
            sound.read (stem, at, part[0], part[1]);
            for (std::size_t c = 0; c < 2; ++c) for (std::size_t i = 0; i < 4096; ++i) sum[c][i] += part[c][i];
        }
        for (std::size_t i = 0; i < 4096; ++i) low.add (sum[0][i], sum[1][i]);
    }
    return low.levels;
}
}

int main (int argc, char** argv)
{
    const double minutes = argc > 1 ? std::atof (argv[1]) : 60, listening = argc > 2 ? std::atof (argv[2]) : 0;
    const auto folder = critic::test::musicFolder();
    if (folder.empty()) { std::puts ("SPRITZ_TEST_MUSIC isn't set"); return 1; }

    const Records records (folder);
    const critic::Sources sources { records, [&] (TrackId t) { return records.sound (t); }, {} };
    const autopilot::Autopilot pilot (*records.library, sources);

    plan::CompileOptions options;
    options.asset = sources.asset;
    plan::SetPlan set;
    std::shared_ptr<const plan::Timeline> timeline;
    std::shared_ptr<const engine::CompiledPlan> compiled;

    do
    {
        const auto step = pilot.next (set, {}, 0, set.items.empty() ? 0 : listening);
        if (! step) { std::printf ("%s\n", step.error().message.c_str()); return 1; }
        if (! set.items.empty()) set.mixes.push_back (step->mix);
        set.items.push_back (step->item);
        set.nextId += 2;

        const auto made = plan::compile (set, records, options);
        if (! made) { std::printf ("%s\n", made.error().message.c_str()); return 1; }
        timeline = made->timeline;
        compiled = made->plan;

        const auto& place = timeline->places.back();
        std::printf ("%5.1f min  %-18s x%g  %-14s %4.1f bars at %5s, in at %4s  %s\n", (double) place.start / rate / 60, records.find (step->item.track)->title.c_str(),
                     step->item.tempoRatio, step->mix.style.c_str(), step->mix.bars, plan::printBar (step->mix.atBar).c_str(), plan::printBar (step->mix.inBar).c_str(), step->why.c_str());
        std::fflush (stdout);
    }
    while ((double) timeline->end < minutes * 60 * rate);

    // What the critic hears.
    int faults = 0;
    for (std::size_t i = 0; i < set.mixes.size(); ++i)
    {
        const auto heard = critic::audition ({ set, set.mixes[i].id, 8, false }, sources);
        if (! heard) { std::printf ("x%d: %s\n", set.mixes[i].id, heard.error().message.c_str()); continue; }
        std::printf ("mix %2d %-14s score %3.0f", (int) i + 1, set.mixes[i].style.c_str(), heard->report.score);
        for (auto& f : heard->report.findings) if (f.level != critic::Finding::Level::fine) std::printf ("  [%s%s] %s", f.level == critic::Finding::Level::fault ? "FAULT " : "", f.id.c_str(), f.text.c_str());
        std::printf ("\n");
        faults += heard->report.hasFault();
    }

    // The whole set in one go, as it would be played.
    engine::Engine engine;
    engine.publish (compiled);
    const Frame latency = engine::Mixer (engine.config()).latency();
    const Frame end = std::min (timeline->end, (Frame) (minutes * 60 * rate));
    std::array<std::vector<float>, 2> block { std::vector<float> (engine::quantum), std::vector<float> (engine::quantum) };
    engine::Output out;
    out.master = { block[0].data(), block[1].data() };
    Listener listener;
    std::ofstream wave;
    if (argc > 3)
    {
        wave.open (argv[3], std::ios::binary);
        const auto put = [&] (std::uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) wave.put ((char) (v >> 8 * i & 0xff)); };
        wave << "RIFF"; put ((std::uint32_t) (end * 4 + 36), 4);
        wave << "WAVEfmt "; put (16, 4); put (1, 2); put (2, 2); put ((std::uint32_t) rate, 4); put ((std::uint32_t) rate * 4, 4); put (4, 2); put (16, 2);
        wave << "data"; put ((std::uint32_t) (end * 4), 4);
    }

    float reduction = 0;
    for (Frame done = 0; done < end + latency; done += engine::quantum)
    {
        engine.render (out);
        if (done % (64 * 256) == 0) { engine.publishSnapshot (0, 0); reduction = std::max (reduction, std::abs (engine.snapshot().limiterReduction)); engine.collect(); }
        if (done < latency) continue;               // off by less than a block, which is a millisecond
        listener.add (block[0].data(), block[1].data(), engine::quantum);
        if (wave.is_open())
            for (std::size_t i = 0; i < (std::size_t) engine::quantum; ++i)
                for (auto& channel : block)
                {
                    const auto v = (std::int16_t) std::lround (std::clamp (channel[i], -1.0f, 1.0f) * 32767);
                    wave.put ((char) (v & 0xff)).put ((char) (v >> 8 & 0xff));
                }
    }

    auto sorted = listener.loudness;
    std::sort (sorted.begin(), sorted.end());
    const auto part = [&] (double p) { return sorted.empty() ? 0.0f : sorted[(std::size_t) (p * (double) (sorted.size() - 1))]; };
    std::printf ("\n%zu tracks, %d mixes with faults. Peak %.2f dB, limiter at most %.1f dB, longest pause %.2f s\n", set.items.size(), faults,
                 20 * std::log10 (listener.peak), reduction, (double) listener.longestQuiet / rate);
    std::printf ("Loudness %.1f LUFS; of 3 s: 1%% %.1f, 10%% %.1f, half %.1f, 90%% %.1f, most %.1f\n", listener.meter.integrated(), part (0.01), part (0.1), part (0.5), part (0.9), part (1));

    // The kicks of each track while it plays alone, at the start and at the end of that time, against its recording.
    std::map<TrackId, std::vector<float>> recordings;
    int latest = 0;
    for (auto& place : timeline->places)
    {
        const auto *in = set.mixInto (place.id), *leaving = set.mixOutOf (place.id);
        const double first = in != nullptr ? timeline->findMix (in->id)->endBeat : place.startBeat, last = leaving != nullptr ? timeline->findMix (leaving->id)->startBeat : place.endBeat;
        const auto& analysis = *records.find (place.track)->analysis;

        std::vector<double> inSet, inRecording;
        for (double beat = std::ceil (first); beat < last && timeline->tempo.frameAt (beat) < (double) end; beat += 1)
        {
            const double here = place.trackBeatAt (beat + 0.001) - 0.001, bar = here / 4;
            const auto isDrop = std::any_of (analysis.sections.begin(), analysis.sections.end(), [bar] (auto& s) { return s.kind == Section::Kind::drop && bar >= s.bar && bar < s.end(); });
            if (! isDrop) continue;
            inSet.push_back (timeline->tempo.frameAt (beat));
            inRecording.push_back (analysis.grid.secondsAt (here) * rate);
        }
        if (inSet.size() < 64) continue;

        auto& recording = recordings[place.track];
        if (recording.empty()) recording = lowEndOf (*records.sound (place.track));
        const auto delay = [&] (std::size_t from)
        {
            const auto cut = [from] (const std::vector<double>& v) { return std::vector<double> (v.begin() + (std::ptrdiff_t) from, v.begin() + (std::ptrdiff_t) from + 32); };
            return delayBetween (attackAround (recording, cut (inRecording)), attackAround (listener.low.levels, cut (inSet)));
        };
        const int early = delay (0), late = delay (inSet.size() - 32);
        latest = std::max ({ latest, std::abs (early), std::abs (late) });
        std::printf ("%5.1f min  %-18s kicks are %+d and %+d ms from where they are in the recording\n", inSet[0] / rate / 60, records.find (place.track)->title.c_str(), early, late);
    }
    std::printf ("At most %d ms off.\n", latest);

    std::filesystem::remove (records.file);
}
