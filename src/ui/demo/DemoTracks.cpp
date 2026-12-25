#include "DemoTracks.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace spritz::ui::demo
{
namespace
{
constexpr std::array titles { "Glass Harbor", "Second Signal", "Low Tide", "Paper Lanterns", "Nine Lives", "Afterimage", "Concrete Garden", "Hold the Line", "Red Eye", "Warm Static",
                              "Kingfisher", "Leave It On", "Northbound", "Soft Machine Room", "Halogen", "Every Other Night", "Copper Wire", "Slow Burner", "Undertow", "Satellite Town",
                              "Bring It Closer", "Marble Halls", "No Return Address", "Salt", "Parallel Lines", "The Long Way Down", "Velvet Rope", "Tin Roof", "Moth", "Overpass",
                              "Give Me Room", "Night Ferry", "Orchard", "Pressure Drop", "Quiet Storm Drain", "Ricochet", "Same Old Sun", "Twelve Steps", "Ultramarine", "Wait for the Bell" };
constexpr std::array firstWords { "Hollow", "Silver", "Distant", "Open", "Broken", "Second", "Blue", "Heavy", "Little", "Empty", "Golden", "Sleepless", "Early" };
constexpr std::array lastWords { "Arcade", "Weather", "Coast", "Hours", "Radio", "Company", "Season", "Mirror", "Avenue", "Machine", "Letters", "Harvest", "Current", "Rooms", "Habit", "Signal", "Water" };
constexpr std::array artists { "Mara Voss", "Kepler Street", "Dana Okoye", "The Night Shift", "Lindqvist", "Tomas Reyes", "Ada & Finch", "Subrosa", "Hollis Grey", "Room 9", "Ines Falk", "Northern Lights Co." };
constexpr std::array versions { "", "", "", " (Extended Mix)", " (Dub)", " (Hollis Grey Remix)", "", " (Live Edit)" };
constexpr std::array genres { "House", "Deep House", "Tech House", "Melodic House", "Techno", "Disco" };
constexpr std::array labels { "Harbor Records", "Nightwork", "Plain Sleeve", "Second Floor" };

struct Plan { Section::Kind kind; int bars; float energy; bool drums, bass, vocals; };
using Kind = Section::Kind;
using Form = std::vector<Plan>;

/** Ways to build a club track. All have at least 144 bars, and end with an outro. */
const std::array<Form, 6>& forms()
{
    static const std::array<Form, 6> all {
        Form { { Kind::intro, 16, 4, true, false, false }, { Kind::verse, 16, 6, true, true, true }, { Kind::build, 8, 5, true, false, true }, { Kind::drop, 32, 8, true, true, false },
               { Kind::breakdown, 16, 3, false, false, true }, { Kind::build, 8, 5, false, false, true }, { Kind::drop, 32, 9, true, true, true }, { Kind::outro, 16, 4, true, false, false } },
        Form { { Kind::intro, 32, 3, true, false, false }, { Kind::verse, 16, 5, true, true, false }, { Kind::breakdown, 24, 2, false, true, false }, { Kind::build, 8, 5, true, false, false },
               { Kind::drop, 48, 9, true, true, false }, { Kind::outro, 32, 5, true, true, false } },
        Form { { Kind::intro, 8, 5, true, false, false }, { Kind::verse, 24, 6, true, true, true }, { Kind::drop, 16, 8, true, true, true }, { Kind::verse, 24, 5, true, true, true },
               { Kind::breakdown, 32, 2, false, false, true }, { Kind::build, 16, 6, false, false, false }, { Kind::drop, 24, 9, true, true, true }, { Kind::outro, 8, 4, true, false, false } },
        Form { { Kind::intro, 16, 2, false, false, true }, { Kind::build, 16, 4, false, true, true }, { Kind::drop, 24, 7, true, true, false }, { Kind::breakdown, 8, 1, false, false, false },
               { Kind::drop, 56, 9, true, true, true }, { Kind::breakdown, 16, 3, false, true, true }, { Kind::outro, 16, 6, true, true, false } },
        Form { { Kind::intro, 24, 6, true, false, false }, { Kind::drop, 48, 7, true, true, false }, { Kind::breakdown, 48, 2, false, false, true }, { Kind::build, 8, 4, false, false, true },
               { Kind::drop, 32, 9, true, true, true }, { Kind::outro, 24, 5, true, false, false } },
        Form { { Kind::intro, 8, 3, true, false, false }, { Kind::verse, 40, 5, true, true, false }, { Kind::build, 4, 6, true, false, false }, { Kind::drop, 32, 7, true, true, true },
               { Kind::verse, 32, 6, true, true, false }, { Kind::breakdown, 12, 3, false, true, true }, { Kind::drop, 24, 8, true, true, true }, { Kind::outro, 16, 2, false, true, false } } };
    return all;
}

std::shared_ptr<TrackAnalysis> makeAnalysis (std::mt19937& random, double bpm, const Form& form)
{
    auto a = std::make_shared<TrackAnalysis>();
    const auto pick = [&] (int n) { return (int) (random() % (unsigned) n); };
    a->grid = BeatGrid::steady (0.12 + pick (40) * 0.01, bpm);
    a->gridConfidence = 0.96f;
    a->key = Key { pick (12), pick (4) != 0 };
    a->keyConfidence = 0.9f;
    a->loudness = -9.0f - (float) pick (40) * 0.1f;
    a->energy = 4.0f + (float) pick (55) * 0.1f;

    int bar = 0;
    for (auto& p : form)
    {
        const int bars = p.bars + (p.kind == Kind::verse ? 8 * pick (2) : 0);
        a->sections.push_back ({ p.kind, bar, bars, p.energy, p.drums, p.bass, p.vocals, 0.9f });
        for (int i = 0; i < bars; ++i)
        {
            if (i % 8 == 0) a->phrases.push_back (bar + i);
            a->barEnergy.push_back (p.energy);
            a->stemActivity.push_back ({ p.drums ? 1.0f : 0.0f, p.bass ? 1.0f : 0.0f, 0.8f, p.vocals ? 1.0f : 0.0f });
        }
        if (p.vocals) a->vocals.push_back ({ bar * 4.0, (bar + bars) * 4.0 - 2.0 });
        bar += bars;
    }

    a->bars = bar;
    a->seconds = a->grid.secondsAt (bar * 4.0) + 1.5;
    a->audibleStart = 0.05;
    a->audibleEnd = a->seconds - 1.0;
    return a;
}

/** A smooth random line, for swells. */
float noise (juce::uint32 seed, double x)
{
    const auto at = [seed] (int i) { std::minstd_rand r (seed * 7919u + (juce::uint32) i * 104729u + 1u); r(); return (float) (r() % 1000u) / 999.0f; };
    const auto i = (int) std::floor (x);
    const auto f = (float) (x - i), s = f * f * (3.0f - 2.0f * f);
    return at (i) * (1.0f - s) + at (i + 1) * s;
}
}

/** The tracks that DemoSet plays need the bars that its mixes are made for. */
static bool isInSet (int index)      { return index == 0 || index == 4 || index == 5 || index == 7 || index == 12 || index == 21; }

std::vector<std::shared_ptr<Track>> makeCollection (int count)
{
    std::vector<std::shared_ptr<Track>> tracks;

    for (int i = 0; i < count; ++i)
    {
        std::mt19937 random ((unsigned) (i * 31 + 7));
        const auto pick = [&] (auto& from) { return from[random() % from.size()]; };
        auto t = std::make_shared<Track>();
        t->id = i + 1;
        t->title = i < (int) titles.size() ? std::string (titles[(std::size_t) i])
                                                  : std::string (firstWords[(std::size_t) i % firstWords.size()]) + " " + lastWords[(std::size_t) i % lastWords.size()] + pick (versions);
        t->artist = artists[(std::size_t) (i * 5 + i / 40) % artists.size()];
        t->album = i % 3 == 0 ? "Night Work, Vol. " + std::to_string (1 + i % 4) : std::string (titles[(std::size_t) (i * 3) % titles.size()]) + " EP";
        t->genre = pick (genres);
        t->label = pick (labels);
        t->year = 2009 + (int) (random() % 17u);
        t->rating = (int) (random() % 6u);
        t->playCount = (int) (random() % 24u);
        t->addedAt = 1766000000 - i * 86400 * 3;
        t->path = "/Music/" + t->artist + "/" + t->title + ".flac";
        t->fileBpm = 120.0 + (double) (random() % 90u) / 10.0;
        t->hasStems = i % 3 != 2;

        auto analysis = makeAnalysis (random, std::round (t->fileBpm * 10.0) / 10.0, forms()[isInSet (i) ? 0 : random() % forms().size()]);
        const auto cue = [&] (int slot, Kind kind, const char* name)
        {
            const auto section = std::find_if (analysis->sections.begin(), analysis->sections.end(), [kind] (auto& s) { return s.kind == kind; });
            t->cues.push_back ({ slot, analysis->grid.secondsAt (section->bar * 4.0), 0.0, name, 0 });
        };
        cue (0, Kind::intro, "Intro");
        cue (1, Kind::drop, "Drop");
        cue (2, Kind::breakdown, "Break");
        if (i % 2 == 0) cue (3, Kind::outro, "Outro");
        t->seconds = analysis->seconds;
        t->analysis = std::move (analysis);
        tracks.push_back (std::move (t));
    }

    return tracks;
}

analysis::Waveform makeWave (const Track& track)
{
    using Column = analysis::Waveform::Column;
    const auto& a = *track.analysis;
    const auto seed = (juce::uint32) track.id;
    std::minstd_rand grain (seed);
    const auto rough = [&] (float amount) { return 1.0f - amount * (float) (grain() % 1000u) / 999.0f; };

    // Each is mixed in its own way: more or less bass, busier or barer on top, pressed hard or left to breathe.
    const auto between = [&] (float from, float to) { return from + (to - from) * (float) (grain() % 1000u) / 999.0f; };
    const float weight = between (0.70f, 1.08f), body = between (0.55f, 1.35f), air = between (0.5f, 1.7f), contrast = between (0.6f, 1.7f);

    analysis::Waveform wave;
    wave.seconds = a.seconds;
    const auto count = (std::size_t) (a.seconds * analysis::Waveform::columnsPerSecond);
    std::vector<Column> whole (count);
    std::array<std::vector<Column>, numStems> stems;
    for (auto& s : stems) s.resize (count);

    for (std::size_t i = 0; i < count; ++i)
    {
        const double beat = a.grid.beatAt ((double) i / analysis::Waveform::columnsPerSecond);
        const int bar = juce::jlimit (0, a.bars - 1, (int) std::floor (beat / 4.0));
        const Section* section = &a.sections.front();
        for (auto& s : a.sections) if (bar >= s.bar && bar < s.end()) section = &s;
        if (beat < 0.0 || beat >= a.bars * 4.0) continue;

        const auto energy = std::pow (section->energy / 9.0f, contrast), in = (float) (beat - std::floor (beat));
        const auto pulse = [&] (double offset, float decay) { const auto t = beat * 1.0 - offset; return std::exp (-(float) (t - std::floor (t)) * decay); };
        const auto progress = (float) ((beat / 4.0 - section->bar) / section->bars);
        const float drums = section->hasDrums ? 1.0f : 0.0f, fills = section->kind == Kind::build ? progress : 0.0f;

        const float force = 0.62f + 0.38f * energy;
        const float kick = force * drums * std::exp (-in * 4.2f) * rough (0.10f);
        const float snare = drums * ((int) std::floor (beat) % 2 != 0 ? std::exp (-in * 8.0f) : 0.0f) * rough (0.45f);
        const float hats = force * drums * (0.55f * pulse (0.5, 9.0f) + 0.28f * (float) std::exp (-std::fmod (beat * 4.0, 1.0) * 4.0)) * rough (0.6f);
        const float roll = fills * (float) std::exp (-std::fmod (beat * (progress > 0.5f ? 4.0 : 2.0), 1.0) * 3.0) * rough (0.4f);
        const float bass = section->hasBass ? (0.35f + 0.55f * noise (seed + 5, std::floor (beat * 2.0) * 0.77)) * (1.0f - 0.8f * std::exp (-in * 5.0f)) * rough (0.12f) : 0.0f;
        const float chords = (0.18f + 0.62f * noise (seed + 11, beat / 1.7)) * (0.45f + 0.55f * energy) * rough (0.45f);
        const float sung = std::fmod (beat, 16.0) < 11.0 && section->hasVocals ? noise (seed + 23, beat * 1.3) : 0.0f, vocal = sung * sung * rough (0.4f);

        const auto column = [&] (float low, float mid, float high)
        {
            const auto byte = [] (float v) { return (std::uint8_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, v) * 255.0f); };
            return Column { byte (low * weight), byte (mid * body), byte (high * air) };
        };

        stems[(std::size_t) Stem::drums][i] = column (0.92f * kick, 0.30f * kick + 0.45f * snare + 0.25f * roll, 0.07f * kick + 0.17f * snare + 0.20f * hats + 0.16f * roll);
        stems[(std::size_t) Stem::bass][i] = column (0.62f * bass, 0.24f * bass, 0.02f * bass);
        stems[(std::size_t) Stem::melody][i] = column (0.10f * chords, 0.50f * chords, 0.09f * chords);
        stems[(std::size_t) Stem::vocals][i] = column (0.06f * vocal, 0.62f * vocal, 0.13f * vocal);

        const auto sum = [&] (std::uint8_t Column::* band)
        {
            float power = 0.0f;
            for (auto& s : stems) { const auto v = (float) (s[i].*band) / 255.0f; power += v * v; }
            return std::sqrt (power);
        };
        whole[i] = column (sum (&Column::low), sum (&Column::mid), sum (&Column::high));
    }

    const auto coarser = [] (const std::vector<Column>& from)
    {
        std::vector<Column> to ((from.size() + 3) / 4);
        for (std::size_t i = 0; i < from.size(); ++i)
        {
            auto& c = to[i / 4];
            c = { std::max (c.low, from[i].low), std::max (c.mid, from[i].mid), std::max (c.high, from[i].high) };
        }
        return to;
    };
    const auto addLevels = [&] (auto& levels, std::vector<Column> first)
    {
        levels.push_back (std::move (first));
        while (levels.back().size() > 256) levels.push_back (coarser (levels.back()));
    };

    addLevels (wave.levels, std::move (whole));
    if (track.hasStems) for (std::size_t s = 0; s < stems.size(); ++s) addLevels (wave.stems[s], std::move (stems[s]));
    return wave;
}

juce::Image makeArtwork (TrackId id, int size)
{
    std::mt19937 random ((unsigned) id * 977u);
    const auto part = [&] { return (float) (random() % 1000u) / 999.0f; };
    juce::Image image (juce::Image::RGB, size, size, false);
    juce::Graphics g (image);
    const auto side = (float) size;
    const float hue = part();
    const auto back = juce::Colour::fromHSV (hue, 0.25f + 0.35f * part(), 0.22f + 0.45f * part(), 1.0f);
    const auto front = juce::Colour::fromHSV (hue + 0.08f + 0.4f * part(), 0.15f + 0.4f * part(), 0.70f + 0.25f * part(), 1.0f);
    g.fillAll (back);
    g.setColour (front);

    switch (random() % 4u)
    {
        case 0:
            g.fillEllipse (juce::Rectangle<float> (side * 0.62f, side * 0.62f).withCentre ({ side * (0.35f + 0.3f * part()), side * (0.4f + 0.3f * part()) }));
            break;
        case 1:
            for (int i = 0; i < 5; ++i) g.fillRect (0.0f, side * (0.12f + 0.18f * (float) i), side * (0.3f + 0.7f * part()), side * 0.07f);
            break;
        case 2:
        {
            juce::Path p;
            p.addTriangle (0.0f, side, side, side, side * part(), side * 0.15f);
            g.fillPath (p);
            break;
        }
        default:
            g.fillRect (0.0f, 0.0f, side * (0.3f + 0.3f * part()), side);
            g.setColour (back.brighter (0.6f));
            g.fillEllipse (side * 0.35f, side * 0.45f, side * 0.4f, side * 0.4f);
    }

    return image;
}
}
