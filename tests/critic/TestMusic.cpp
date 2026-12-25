#include "TestMusic.h"
#include "media/RamPcm.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace spritz::critic::test
{
namespace
{
namespace files = std::filesystem;
using Json = nlohmann::json;

constexpr std::size_t mostLoaded = 6;           // 200 MB each

std::array<std::vector<float>, 2> readWave (const files::path& path)
{
    std::ifstream in (path, std::ios::binary);
    std::vector<unsigned char> bytes ((std::size_t) files::file_size (path));
    in.read ((char*) bytes.data(), (std::streamsize) bytes.size());

    const auto number = [&] (std::size_t at) { return (std::size_t) bytes[at] | (std::size_t) bytes[at + 1] << 8 | (std::size_t) bytes[at + 2] << 16 | (std::size_t) bytes[at + 3] << 24; };
    std::array<std::vector<float>, 2> sound;

    for (std::size_t at = 12; at + 8 <= bytes.size(); at += 8 + number (at + 4) + (number (at + 4) & 1))
    {
        if (std::memcmp (&bytes[at], "data", 4) != 0) continue;
        const auto frames = std::min (number (at + 4), bytes.size() - at - 8) / 6;
        for (auto& channel : sound) channel.resize (frames);
        for (std::size_t i = 0; i < frames * 2; ++i)
        {
            const auto* b = &bytes[at + 8 + i * 3];
            const auto value = (std::int32_t) ((std::uint32_t) b[0] << 8 | (std::uint32_t) b[1] << 16 | (std::uint32_t) b[2] << 24);
            sound[i & 1][i / 2] = (float) ((double) value / 2147483648.0);
        }
        break;
    }

    if (sound[0].empty()) throw std::runtime_error ("can't read " + path.string());
    return sound;
}

TrackRef readTruth (const files::path& folder, TrackId id)
{
    std::ifstream in (folder / "truth.json");
    const auto truth = Json::parse (in);
    auto analysis = std::make_shared<TrackAnalysis>();
    auto& a = *analysis;

    std::vector<BeatGrid::Anchor> anchors;
    for (auto& x : truth["anchors"]) anchors.push_back ({ x["beat"], x["seconds"] });
    a.grid = BeatGrid::fromAnchors (std::move (anchors));
    a.gridConfidence = 1;
    a.key = Key::parse (truth["key"].get<std::string>());
    a.keyConfidence = 1;
    a.tuningCents = truth["tuningCents"];
    a.seconds = truth["seconds"];
    a.loudness = truth["loudness"]["drop"];
    a.integratedLoudness = truth["loudness"]["integrated"];
    a.truePeak = truth["loudness"]["truePeak"];
    a.bars = truth["bars"];
    a.audibleStart = truth["audibleStart"];
    a.audibleEnd = truth["audibleEnd"];
    a.phrases = truth["phrases"].get<std::vector<int>>();
    a.barEnergy.assign ((std::size_t) a.bars, 1);

    for (auto& x : truth["sections"])
    {
        Section s;
        s.kind = sectionKind (x["kind"].get<std::string>()).value();
        s.bar = x["bar"];
        s.bars = x["bars"];
        s.energy = x["energy"];
        s.hasDrums = x["hasDrums"];
        s.hasBass = x["hasBass"];
        s.hasVocals = x["hasVocals"];
        s.confidence = 1;
        a.sections.push_back (s);
        for (int bar = s.bar; bar < std::min (s.end(), a.bars); ++bar) a.barEnergy[(std::size_t) bar] = s.energy;
    }
    a.energy = std::max_element (a.sections.begin(), a.sections.end(), [] (auto& x, auto& y) { return x.energy < y.energy; })->energy;

    a.stemActivity.assign ((std::size_t) a.bars, std::vector<float> ((std::size_t) numStems));
    for (std::size_t s = 0; s < (std::size_t) numStems; ++s)
    {
        const auto values = truth["stemActivity"][std::string (stemNames[s])].get<std::vector<float>>();
        for (std::size_t bar = 0; bar < std::min (values.size(), a.stemActivity.size()); ++bar) a.stemActivity[bar][s] = values[bar];
    }
    a.stemActivityIsEstimated = false;
    for (auto& x : truth["vocals"]) a.vocals.push_back ({ x["start"], x["end"] });

    Track track;
    track.id = id;
    track.path = (folder / "mix.wav").string();
    track.title = truth["title"];
    track.artist = truth["artist"];
    track.genre = truth["genre"];
    track.seconds = a.seconds;
    track.hasStems = true;
    track.analysis = std::move (analysis);
    return std::make_shared<const Track> (std::move (track));
}
}

std::string musicFolder()
{
    const auto* folder = std::getenv ("SPRITZ_TEST_MUSIC");
    return folder != nullptr ? (files::path (folder) / "generated").string() : std::string();
}

TestMusic::TestMusic (const std::string& f) : folder (f)
{
    for (auto& entry : files::directory_iterator (folder))
        if (files::exists (entry.path() / "truth.json")) all.push_back (entry.path().filename().string());
    std::sort (all.begin(), all.end());
    for (std::size_t i = 0; i < all.size(); ++i) tracks.push_back (readTruth (files::path (folder) / all[i], (TrackId) i + 1));
}

TrackRef TestMusic::find (TrackId id) const
{
    if (id < 1 || id > (TrackId) tracks.size()) return nullptr;
    auto track = *tracks[(std::size_t) id - 1];
    track.hasStems = withStems;
    return std::make_shared<const Track> (std::move (track));
}

TrackId TestMusic::id (const std::string& name) const
{
    const auto found = std::find (all.begin(), all.end(), name);
    if (found == all.end()) throw std::runtime_error ("no track " + name);
    return (TrackId) (found - all.begin()) + 1;
}

void TestMusic::replace (TrackId id, TrackAnalysis a)
{
    auto track = *tracks[(std::size_t) id - 1];
    track.analysis = std::make_shared<const TrackAnalysis> (std::move (a));
    tracks[(std::size_t) id - 1] = std::make_shared<const Track> (std::move (track));
}

AssetRef TestMusic::sound (TrackId id) const
{
    if (id < 1 || id > (TrackId) all.size()) return nullptr;
    const std::lock_guard guard (lock);
    const auto key = std::pair (id, withStems);

    if (const auto found = loaded.find (key); found != loaded.end())
    {
        std::erase (recent, key);
        recent.push_back (key);
        return found->second;
    }

    std::vector<std::array<std::vector<float>, 2>> sounds;
    const auto place = files::path (folder) / all[(std::size_t) id - 1];
    if (withStems)  for (const auto& stem : stemNames) sounds.push_back (readWave (place / (std::string (stem) + ".wav")));
    else            sounds.push_back (readWave (place / "mix.wav"));

    std::vector<RamPcm::Stereo> spans;
    for (auto& s : sounds) spans.push_back ({ s[0], s[1] });
    auto made = RamPcm::make (spans);
    if (! made) throw std::runtime_error (made.error().message);

    if (recent.size() >= mostLoaded)
    {
        loaded.erase (recent.front());
        recent.erase (recent.begin());
    }
    recent.push_back (key);
    return loaded[key] = *made;
}

Sources TestMusic::sources() const
{
    return { *this, [this] (TrackId id) { return sound (id); }, [] (std::string_view) { return AssetRef(); } };
}
}
