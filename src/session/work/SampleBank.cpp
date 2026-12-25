#include "SampleBank.h"
#include "analysis/Analyzer.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace spritz::session
{
namespace
{
namespace fs = std::filesystem;

std::string utf8 (const fs::path& path)
{
    const auto text = path.u8string();
    return { text.begin(), text.end() };
}
}

SampleBank::SampleBank (const std::string& folder, double rate) : sampleRate (rate)
{
    if (folder.empty()) return;
    static constexpr std::array endings { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg" };

    std::error_code problem;
    for (fs::recursive_directory_iterator file (fs::path (std::u8string (folder.begin(), folder.end())), problem), end; ! problem && file != end; file.increment (problem))
    {
        std::error_code unknown;
        if (! file->is_regular_file (unknown)) continue;
        if (std::find (endings.begin(), endings.end(), dsp::lowerCase (utf8 (file->path().extension()))) == endings.end()) continue;
        entries.emplace (dsp::lowerCase (utf8 (file->path().stem())), Entry { utf8 (file->path()), nullptr });
    }
    readIndex (folder);
}

/** Beside the sounds that come with the program lies a list of what they are. Other folders have none. */
void SampleBank::readIndex (const std::string& folder)
{
    std::ifstream in (fs::path (std::u8string (folder.begin(), folder.end())) / "index.json");
    if (! in) return;
    const auto index = nlohmann::json::parse (in, nullptr, false);
    if (! index.is_object() || ! index.contains ("sounds") || ! index["sounds"].is_array()) return;

    for (auto& sound : index["sounds"])
        if (sound.is_object() && sound.contains ("name") && sound["name"].is_string() && sound.contains ("beats") && sound["beats"].is_number())
            if (const auto found = entries.find (sound["name"].get<std::string>()); found != entries.end()) found->second.beats = sound["beats"].get<double>();
}

double SampleBank::beatsOf (std::string_view name) const
{
    const auto found = entries.find (name);
    return found != entries.end() ? found->second.beats : 0;
}

Result<AssetRef> SampleBank::open (const std::string& nameOrPath)
{
    if (has (nameOrPath))
    {
        if (auto asset = find (nameOrPath)) return asset;
        return Error { nameOrPath + " can't be read" };
    }

    constexpr double longest = 15 * 60;         // seconds. More is a track and belongs on a deck
    std::error_code problem;
    if (! fs::is_regular_file (fs::path (std::u8string (nameOrPath.begin(), nameOrPath.end())), problem)) return Error { "The file isn't there any more" };
    const auto audio = analysis::decode (nameOrPath);
    if (! audio) return audio.error();
    if ((double) audio->frames() > longest * audio->sampleRate) return Error { "This is longer than 15 minutes. Load it on a deck instead" };
    return analysis::makeAsset (audio->sampleRate == sampleRate ? *audio : analysis::resample (*audio, sampleRate), sampleRate);
}

AssetRef SampleBank::find (std::string_view name)
{
    const std::lock_guard lock (mutex);
    const auto found = entries.find (dsp::lowerCase (name));
    if (found == entries.end()) return nullptr;

    auto& entry = found->second;
    if (entry.asset != nullptr || entry.isBroken) return entry.asset;

    const auto audio = analysis::decode (entry.file);
    entry.isBroken = ! audio;
    if (audio) entry.asset = analysis::makeAsset (audio->sampleRate == sampleRate ? *audio : analysis::resample (*audio, sampleRate), sampleRate);
    return entry.asset;
}

std::vector<std::string> SampleBank::names() const
{
    std::vector<std::string> result;
    for (auto& [name, entry] : entries) result.push_back (name);
    return result;
}
}
