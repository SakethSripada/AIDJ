#include "SampleBank.h"
#include "analysis/Analyzer.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <array>
#include <filesystem>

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
