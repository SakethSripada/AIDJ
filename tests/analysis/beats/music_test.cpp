#include "analysis/Analyzer.h"
#include "analysis/beats/GridFinder.h"
#include "analysis/key/KeyFinder.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <sstream>

using namespace spritz;
using namespace spritz::analysis;

namespace
{
/** What follows a name in a truth.json. It is a list of numbers or a word, so this needs no parser. */
std::istringstream after (const std::string& text, const std::string& name)
{
    const auto at = text.find ("\"" + name + "\":");
    return std::istringstream (at == std::string::npos ? "" : text.substr (at + name.size() + 3));
}

struct Truth { std::vector<double> beats; int first = 0; std::string key; };

Truth readTruth (const std::filesystem::path& file)
{
    std::ifstream stream (file);
    const std::string text ((std::istreambuf_iterator<char> (stream)), {});
    Truth truth;

    auto beats = after (text, "beats");
    char separator = 0;
    beats >> separator;
    for (double beat; separator != ']' && beats >> beat; beats >> separator) truth.beats.push_back (beat);

    after (text, "firstBeat") >> truth.first;
    auto key = after (text, "key");
    std::getline (key, truth.key, '"');
    std::getline (key, truth.key, '"');
    return truth;
}
}

TEST_CASE ("The beats and keys of the test music are found", "[beats][music]")
{
    const auto *music = std::getenv ("SPRITZ_TEST_MUSIC"), *models = std::getenv ("SPRITZ_TEST_MODELS");
    if (music == nullptr) SKIP ("SPRITZ_TEST_MUSIC isn't set");

    // A plain one, one in half time, one that starts late and one with a swing.
    for (const char* name : { "house_am_124", "trap_ebm_140", "dnb_bb_172", "hiphop_csharpm_90" })
    {
        const auto folder = std::filesystem::path (music) / "generated" / name;
        const auto truth = readTruth (folder / "truth.json");
        const auto audio = decode ((folder / "mix.wav").string());
        INFO (name);
        REQUIRE (audio);
        REQUIRE (truth.beats.size() > 100);

        const auto sound = dsp::SampleBuffer::create (audio->channels[0], audio->channels[1], audio->sampleRate);
        const auto bands = MelSpectrogram::of (*sound);
        std::vector<float> mono (audio->frames());
        for (std::size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (audio->channels[0][i] + audio->channels[1][i]);
        const auto start = std::find_if (mono.begin(), mono.end(), [] (float x) { return std::abs (x) > 0.001f; }) - mono.begin();

        std::optional<BeatOdds> odds;
        if (models != nullptr)
        {
            auto model = BeatModel::load (models);
            REQUIRE (model);
            auto heard = model->listen (bands, {});
            REQUIRE (heard);
            odds = std::move (*heard);
        }

        const auto found = findGrid ({ *sound, OnsetCurve::of (mono, audio->sampleRate), bands, odds ? &*odds : nullptr, (double) start / audio->sampleRate, (double) mono.size() / audio->sampleRate });
        double worst = 0;
        for (std::size_t i = 0; i < truth.beats.size(); ++i) worst = std::max (worst, std::abs (found.grid.secondsAt ((double) i + truth.first) - truth.beats[i]));
        CHECK (worst < 0.001);
        CHECK (found.confidence > 0.6f);

        const auto key = findKey (*sound, nullptr);
        CHECK (key.key == Key::parse (truth.key));
    }
}
