#include "analysis/models/ModelFiles.h"

#include "analysis/Analyzer.h"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <picosha2.h>

namespace aidj::analysis
{
namespace
{
namespace fs = std::filesystem;

constexpr std::string_view beatThis = "Beat This! by Francesco Foscarin, Jan Schlueter and Gerhard Widmer",
                           beatThisSource = "https://github.com/CPJKU/beat_this",
                           spleeter = "Spleeter by Deezer",
                           spleeterSource = "https://github.com/deezer/spleeter/releases/download/v1.4.0/4stems.tar.gz";
constexpr std::int64_t spleeterBytes = 19684358;

constexpr std::array files {
    ModelFile { ModelSet::beats, "beat_this_small1.onnx", 10401034, "1ce1b5e278609480ac21cc3e90ae8e44b45304026a6b8d989d047b8bf97710b0", beatThis, "MIT", beatThisSource, true },
    ModelFile { ModelSet::key, "keynet.onnx", 1852740, "c06941270ff95b597dd70a0d45d1fa8855de075b6b1df06fd94bb41492718cd1", "MusicalKeyCNN by Alexander Sommer", "MIT",
                "https://github.com/a1ex90/MusicalKeyCNN", true },
    ModelFile { ModelSet::key, "keynet.onnx", 1852740, "c06941270ff95b597dd70a0d45d1fa8855de075b6b1df06fd94bb41492718cd1", "MusicalKeyCNN by Alexander Sommer", "MIT",
                "https://github.com/a1ex90/MusicalKeyCNN", true },
    ModelFile { ModelSet::spleeter, "spleeter-drums.onnx", spleeterBytes, "c671e3655ca70584c9536bd2e7d306ed693e6fd70190b8ebb6bbdc55f36bf258", spleeter, "MIT", spleeterSource, true },
    ModelFile { ModelSet::spleeter, "spleeter-bass.onnx", spleeterBytes, "b6f1bc3a560862f354dd6985e6ab0afe54a2159ee6836475c77b679355b04e6c", spleeter, "MIT", spleeterSource, true },
    ModelFile { ModelSet::spleeter, "spleeter-melody.onnx", spleeterBytes, "34f401ae7e2cdd802e93f6300d688a9b7463ef5a9ed28d19b34568670b88d1c6", spleeter, "MIT", spleeterSource, true },
    ModelFile { ModelSet::spleeter, "spleeter-vocals.onnx", spleeterBytes, "885132b512361743fc607f3af7ba9fcf03a96197d25832688fb7ae7ec8a915f0", spleeter, "MIT", spleeterSource, true },
    ModelFile { ModelSet::demucs, "htdemucs.onnx", 0, "", "Hybrid Transformer Demucs by Simon Rouard, Francisco Massa and Alexandre Defossez",
                "The code is MIT. The weights have no clear license", "https://github.com/adefossez/demucs", false },
};

fs::path pathFrom (const std::string& utf8)     { return fs::path (std::u8string (utf8.begin(), utf8.end())); }
}

std::span<const ModelFile> modelFiles()         { return files; }

std::string pathOf (const std::string& folder, std::string_view name)
{
    return folder.empty() || folder.back() == '/' || folder.back() == '\\' ? folder + std::string (name) : folder + "/" + std::string (name);
}

bool isPresent (const std::string& folder, const ModelFile& model)
{
    if (folder.empty()) return false;
    std::error_code problem;
    const auto size = fs::file_size (pathFrom (pathOf (folder, model.name)), problem);
    // The size of a file that people make themselves depends on their tools.
    return ! problem && (model.isOffered ? size == (std::uintmax_t) model.bytes : size > 0);
}

bool hasModels (const std::string& folder, ModelSet set)
{
    return std::ranges::all_of (files, [&] (const ModelFile& model) { return model.set != set || isPresent (folder, model); });
}

std::vector<ModelFile> missingModels (const std::string& folder)
{
    std::vector<ModelFile> missing;
    std::ranges::copy_if (files, std::back_inserter (missing), [&] (const ModelFile& model) { return model.isOffered && ! isPresent (folder, model); });
    return missing;
}

Status verify (const std::string& file, const ModelFile& model)
{
    std::ifstream stream (pathFrom (file), std::ios::binary);
    if (! stream) return Error { file + " can't be read." };

    std::vector<unsigned char> digest (picosha2::k_digest_size);
    picosha2::hash256 (stream, digest.begin(), digest.end());
    const auto found = picosha2::bytes_to_hex_string (digest.begin(), digest.end());
    if (found == model.sha256) return Ok {};
    return Error { file + " isn't the file it should be, which usually means that its download was cut short. Delete it and download it again." };
}

bool Models::canSeparate() const                { return hasModels (folder, ModelSet::demucs) || hasModels (folder, ModelSet::spleeter); }
bool Models::canFindBeats() const               { return hasModels (folder, ModelSet::beats); }
}
