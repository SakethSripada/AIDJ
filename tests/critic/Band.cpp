#include "Band.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <random>

namespace spritz::critic::test
{
namespace
{
constexpr double rate = 44100, pi = std::numbers::pi;
constexpr int loopBars = 4;

bool hasGroove (int bar)        { return bar >= 0 && bar < Band::bars && (bar < 24 || bar >= 32); }
bool isFull (int bar)           { return (bar >= 8 && bar < 24) || (bar >= 32 && bar < 48); }

using Loop = std::vector<float>;

/** Adds a sound that decays from where it starts. */
template <class Wave>
void strike (Loop& loop, double at, double seconds, const Wave& wave)
{
    const auto from = (std::size_t) std::lround (at), length = (std::size_t) (seconds * rate);
    for (std::size_t i = 0; i < length; ++i) loop[(from + i) % loop.size()] += (float) wave ((double) i / rate);
}

double toHz (double note)       { return 440 * std::exp2 ((note - 69) / 12); }

/** Four bars of each stem, over and over, with the parts of the form switched on and off. */
class Performance : public PcmAsset
{
public:
    explicit Performance (const Song& s) : song (s), beat (rate * 60 / s.bpm), origin ((Frame) std::lround (s.silenceBefore * rate))
    {
        for (auto& l : loops) l.assign ((std::size_t) std::lround (beat * 4 * loopBars), 0.0f);
        playDrums();
        playNotes();
        const float gain = 0.5f * std::pow (10.0f, s.loudness / 20);
        for (auto& l : loops) for (auto& x : l) x *= gain;
    }

    Frame frames() const override               { return origin + (Frame) (beat * 4 * Band::bars) + 22050; }
    int stems() const override                  { return song.hasStems ? numStems : 1; }

    bool read (int stem, Frame start, std::span<float> left, std::span<float> right) const noexcept override
    {
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            const Frame at = start + (Frame) i - origin;
            float x = 0;
            if (at >= 0)
            {
                const double beats = (double) at / beat;
                const int bar = (int) (beats / 4);
                const auto place = (std::size_t) at % loops[0].size();
                const auto part = [&] (std::size_t s) { return sounds (s, bar, beats) ? loops[s][place] : 0.0f; };
                if (song.hasStems) x = part ((std::size_t) stem);
                else for (std::size_t s = 0; s < (std::size_t) numStems; ++s) x += part (s);
            }
            left[i] = right[i] = x;
        }
        return true;
    }

private:
    bool sounds (std::size_t stem, int bar, double beats) const
    {
        if (bar >= Band::bars) return false;
        if (stem == (std::size_t) Stem::drums) return hasGroove (bar);
        if (stem == (std::size_t) Stem::bass) return isFull (bar);
        if (stem == (std::size_t) Stem::melody) return bar >= 8 && bar < 48;
        return std::any_of (song.vocals.begin(), song.vocals.end(), [beats] (auto& v) { return beats >= v.start && beats < v.end; });
    }

    void playDrums()
    {
        auto& drums = loops[(std::size_t) Stem::drums];
        std::minstd_rand random (7);
        std::uniform_int_distribution<int> any (-1000, 1000);
        const auto noise = [&] { return any (random) * 0.001; };

        for (int b = 0; b < loopBars * 4; ++b)
        {
            strike (drums, b * beat, 0.3, [] (double t) { return 0.9 * std::exp (-t * 12) * std::sin (2 * pi * (50 * t + 5 * (1 - std::exp (-t * 40)))); });
            strike (drums, (b + 0.5) * beat, 0.08, [&] (double t) { return 0.25 * std::exp (-t * 60) * noise(); });
            if (b % 2 == 1) strike (drums, b * beat, 0.2, [&] (double t) { return std::exp (-t * 22) * (0.35 * noise() + 0.2 * std::sin (2 * pi * 190 * t)); });
        }
    }

    void playNotes()
    {
        // One minor chord after the other: the first, the fourth, the first, the fifth.
        constexpr std::array steps { 0, 5, 0, 7 };
        for (int bar = 0; bar < loopBars; ++bar)
        {
            const double root = 36 + (song.root + steps[(std::size_t) bar]) % 12, start = bar * 4 * beat;
            for (int eighth = 0; eighth < 8; ++eighth)
            {
                const double at = start + (eighth + 0.0) * beat / 2;
                if (eighth % 2 == 1)
                    strike (loops[(std::size_t) Stem::bass], at, 0.4 * beat / rate, [f = toHz (root)] (double t) { return 0.35 * std::exp (-t * 3) * (std::sin (2 * pi * f * t) + 0.3 * std::sin (4 * pi * f * t)); });
                for (const double note : { 24.0, 27.0, 31.0 })
                    strike (loops[(std::size_t) Stem::melody], at, 0.48 * beat / rate, [f = toHz (root + note)] (double t)
                            { return 0.1 * std::exp (-t * 4) * (std::sin (2 * pi * f * t) + 0.5 * std::sin (4 * pi * f * t) + 0.25 * std::sin (6 * pi * f * t)); });
            }

            // A syllable on each beat, on the root of the key, which fits every chord.
            for (int b = 0; b < 4; ++b)
                strike (loops[(std::size_t) Stem::vocals], start + b * beat, 0.95 * beat / rate, [f = toHz (57 + song.root % 12)] (double t)
                {
                    const double phase = 2 * pi * f * t + 0.3 * std::sin (2 * pi * 5 * t);
                    return 0.18 * std::min (1.0, t * 50) * (std::sin (phase) + 0.6 * std::sin (2 * phase) + 0.4 * std::sin (3 * phase) + 0.2 * std::sin (5 * phase));
                });
        }
    }

    Song song;
    double beat;
    Frame origin;
    std::array<Loop, numStems> loops;
};

TrackRef describe (const Song& s, TrackId id)
{
    auto analysis = std::make_shared<TrackAnalysis>();
    auto& a = *analysis;
    a.grid = BeatGrid::steady (s.silenceBefore + s.gridError, s.bpm).withDownbeatMoved (s.downbeatError);
    a.gridConfidence = 1;
    a.key = Key { s.root % 12, true };
    a.keyConfidence = 1;
    a.loudness = a.integratedLoudness = -14;
    a.truePeak = -6;
    a.bars = Band::bars;
    a.audibleStart = s.silenceBefore;
    a.audibleEnd = s.silenceBefore + Band::bars * 240 / s.bpm;
    a.seconds = a.audibleEnd + 0.5;
    a.vocals = s.vocals;

    using Kind = Section::Kind;
    const auto section = [&] (Kind kind, int bar, int bars, float energy, bool drums, bool bass) { a.sections.push_back ({ kind, bar, bars, energy, drums, bass, false, 1 }); };
    section (Kind::intro, 0, 8, 5, true, false);
    section (Kind::drop, 8, 16, 8, true, true);
    section (Kind::breakdown, 24, 8, 3, false, false);
    section (Kind::drop, 32, 16, 9, true, true);
    section (Kind::outro, 48, 8, 5, true, false);
    for (const auto& x : a.sections) for (int i = 0; i < x.bars; ++i) a.barEnergy.push_back (x.energy);
    for (int bar = 0; bar < Band::bars; bar += 8) a.phrases.push_back (bar);
    for (int bar = 0; bar < Band::bars; ++bar)
    {
        const bool isSung = std::any_of (s.vocals.begin(), s.vocals.end(), [bar] (auto& v) { return v.start < bar * 4 + 4 && v.end > bar * 4; });
        a.stemActivity.push_back ({ hasGroove (bar) ? 1.0f : 0.0f, isFull (bar) ? 1.0f : 0.0f, bar >= 8 && bar < 48 ? 1.0f : 0.0f, isSung ? 1.0f : 0.0f });
    }
    a.stemActivityIsEstimated = false;

    Track track;
    track.id = id;
    track.title = s.name;
    track.seconds = a.seconds;
    track.hasStems = s.hasStems;
    track.analysis = std::move (analysis);
    return std::make_shared<const Track> (std::move (track));
}
}

Band::Band (const std::vector<Song>& songs)
{
    for (const auto& s : songs)
    {
        const auto id = (TrackId) entries.size() + 1;
        ids[s.name] = id;
        entries.push_back ({ describe (s, id), std::make_shared<const Performance> (s) });
    }
}

TrackRef Band::find (TrackId id) const
{
    return id >= 1 && id <= (TrackId) entries.size() ? entries[(std::size_t) id - 1].track : nullptr;
}

Sources Band::sources() const
{
    return { *this, [this] (TrackId id) { ++asked; return entries.at ((std::size_t) id - 1).sound; }, [] (std::string_view) { return AssetRef(); } };
}
}
