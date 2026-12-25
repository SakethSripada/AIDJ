#include "Room.h"
#include "library/Library.h"
#include <cmath>
#include <fstream>
#include <map>
#include <mutex>
#include <numbers>
#include <stdexcept>

namespace spritz::session::test
{
namespace
{
class Sound final : public PcmAsset
{
public:
    explicit Sound (std::vector<float> s) : samples (std::move (s)) {}
    Frame frames() const override               { return (Frame) samples.size(); }
    int stems() const override                  { return 1; }

    bool read (int, Frame start, std::span<float> left, std::span<float> right) const noexcept override
    {
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            const auto at = start + (Frame) i;
            left[i] = right[i] = at >= 0 && at < frames() ? samples[(std::size_t) at] : 0.0f;
        }
        return true;
    }

private:
    std::vector<float> samples;
};

double tempoOf (int track)                      { return 122 + track % 6; }
}

Folder::Folder()
{
    static std::atomic<int> number { 0 };
    const auto unique = std::to_string (std::chrono::steady_clock::now().time_since_epoch().count()) + "-" + std::to_string (++number);
    path = std::filesystem::temp_directory_path() / ("spritz-session-" + unique);
    std::filesystem::create_directories (path);
}

Folder::~Folder()                               { std::error_code ignored; std::filesystem::remove_all (path, ignored); }
std::string Folder::operator/ (const std::string& name) const
{
    const auto text = (path / name).u8string();
    return { text.begin(), text.end() };
}

AssetRef groove (double bpm, double seconds, double toneHz, double sampleRate)
{
    std::vector<float> s ((std::size_t) (seconds * sampleRate));
    const double beat = 60 / bpm;
    for (std::size_t i = 0; i < s.size(); ++i)
    {
        const double t = (double) i / sampleRate, since = std::fmod (t, beat);
        const double kick = std::exp (-since * 18) * std::sin (2 * std::numbers::pi * (50 * since + 4 * (1 - std::exp (-since * 30))));
        s[i] = (float) (0.4 * kick + 0.12 * std::sin (2 * std::numbers::pi * toneHz * t) + 0.12 * std::sin (2 * std::numbers::pi * 82 * t));
    }
    return std::make_shared<Sound> (std::move (s));
}

//==============================================================================
Room::Room (int tracks, int bars) : trackBars (bars)
{
    options.libraryFile = folder / "library.db";
    options.cacheFolder = folder / "cache";
    options.recordingFolder = folder / "recordings";
    options.startsThreads = false;
    open (tracks);
}

Room::~Room() = default;

void Room::open (int tracks)
{
    options.clock = [this] { return (std::int64_t) (1800000000000 + seconds * 1000); };
    options.loadSound = [this] (const Track& t) -> Result<AssetRef>
    {
        if (cantLoad) return Error { "the disk is gone" };
        // The same few sounds over and over, since making them takes longer than playing them.
        static std::mutex mutex;
        static std::map<std::pair<int, int>, AssetRef> made;
        const std::lock_guard lock (mutex);
        const int kind = (int) (t.id % 6), bars = (int) std::lround (t.seconds * tempoOf ((int) t.id) / 240);
        auto& asset = made[{ kind, bars }];
        if (asset == nullptr) asset = groove (tempoOf ((int) t.id), t.seconds, 220 * std::pow (2.0, kind / 12.0));
        return asset;
    };

    {
        auto opened = library::Library::open (options.libraryFile);
        if (! opened) throw std::runtime_error (opened.error().message);
        auto& library = **opened;

        std::vector<std::string> files;
        for (int i = library.size(); i < tracks; ++i)
        {
            files.push_back (folder / ("Track " + std::to_string (100 + i) + ".wav"));
            std::ofstream (std::filesystem::path (std::u8string (files.back().begin(), files.back().end()))) << "not really sound " << i;
        }
        if (! files.empty()) (void) library.add (files);

        for (auto& match : library.search ({}).items)
        {
            if (match.track->analysis != nullptr) continue;
            const auto id = match.track->id;
            const double bpm = tempoOf ((int) id);
            auto a = std::make_shared<TrackAnalysis>();
            a->seconds = trackBars * 240 / bpm;             // the library takes the length from here
            a->grid = BeatGrid::steady (0, bpm);
            a->gridConfidence = 1;
            a->bars = trackBars;
            for (int bar = 0; bar < trackBars; bar += 8) a->phrases.push_back (bar);
            for (int bar = 0; bar < trackBars; bar += 16)
            {
                Section s;
                s.bar = bar;
                s.bars = std::min (16, trackBars - bar);
                s.kind = bar == 0 ? Section::Kind::intro : bar + 16 >= trackBars ? Section::Kind::outro : Section::Kind::drop;
                s.hasDrums = s.hasBass = true;
                a->sections.push_back (s);
            }
            a->barEnergy.assign ((std::size_t) trackBars, 6.0f);
            a->energy = 6;
            if (const auto done = library.setAnalysis (id, a); ! done) throw std::runtime_error (done.error().message);
        }
    }
    restart();
}

void Room::restart()
{
    auto created = Session::create (options);
    if (! created) throw std::runtime_error (created.error().message);
    session = *created;
    session->audio().prepare (44100, 882);
}

void Room::crash()
{
    // The journal as it is now is all that is left. A clean end afterwards must not touch it.
    const auto file = options.libraryFile + ".session";
    const auto kept = file + ".kept";
    std::filesystem::copy_file (file, kept, std::filesystem::copy_options::overwrite_existing);
    session.reset();
    std::filesystem::rename (kept, file);
}

void Room::play (double wanted)
{
    constexpr int block = 882;                              // 20 ms
    std::vector<float> left ((std::size_t) block), right (left.size());

    for (const double end = seconds + wanted; seconds < end - 1.0e-9; seconds += 0.02)
    {
        AudioLoop::Buses buses;
        buses.master = { left.data(), right.data() };
        session->audio().process (buses, block, (std::uint64_t) (seconds * 1.0e9));

        // A kick comes at least every half second, so anything longer than its pause is a hole.
        float loudest = 0;
        for (const float x : left) loudest = std::max (loudest, std::abs (x));
        peak = std::max (peak, loudest);
        if (loudest > 0.02f) { hasBegun = true; silence = 0; }
        else if (hasBegun) longestSilence = std::max (longestSilence, silence += 0.02);
        if (keepsSound) sound.insert (sound.end(), left.begin(), left.end());

        session->step();
    }
}

bool Room::playUntil (const std::function<bool()>& isSo, double most)
{
    for (double passed = 0; passed < most; passed += 0.1)
    {
        if (isSo()) return true;
        play (0.1);
    }
    return isSo();
}

EditResult Room::edit (const std::string& script, Actor by, bool shift)
{
    EditRequest r;
    r.script = script;
    r.by = std::move (by);
    r.shiftIfLate = shift;
    const auto done = session->edit (r);
    if (! done) throw std::runtime_error (script + ": " + done.error().message);
    return *done;
}

std::string Room::failedEdit (EditRequest r)
{
    const auto done = session->edit (r);
    return done ? "" : done.error().message;
}

std::vector<LogEntry> Room::log (LogEntry::Kind kind) const
{
    auto all = session->events (0);
    std::erase_if (all, [kind] (auto& e) { return e.kind != kind; });
    return all;
}

std::string Room::problems() const
{
    std::string text;
    for (auto& e : log (LogEntry::Kind::problem)) if (e.text.find ("too slow for a moment") == std::string::npos) text += e.text + "\n";
    return text;
}
}
