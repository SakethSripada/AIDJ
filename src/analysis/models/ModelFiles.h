#pragma once

#include "base/Result.h"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

/** The neural networks that the analysis can use. They are too large for the repository, so the app
    downloads them from its releases into a folder, and everything works, less well, until it has. */
namespace spritz::analysis
{
/** Files that are only of use together. */
enum class ModelSet : std::uint8_t { beats, key, spleeter, demucs };

struct ModelFile
{
    ModelSet set;
    std::string_view name;                      // of the file, also in the release
    std::int64_t bytes;
    std::string_view sha256;                    // in lower case
    std::string_view work, license, source;     // what it was made from

    /** Whether it can be downloaded with the app. Demucs can't, as its authors say that they are unable to
        license the weights. Whoever has them can convert them with tools/models/htdemucs.py. */
    bool isOffered;
};

std::span<const ModelFile> modelFiles();

std::string pathOf (const std::string& folder, std::string_view name);

/** Looks only at names and sizes, which is quick. */
bool isPresent (const std::string& folder, const ModelFile&);
bool hasModels (const std::string& folder, ModelSet);
std::vector<ModelFile> missingModels (const std::string& folder);       // of those that are offered

/** Reads the whole file, for after a download. The error says what is wrong. */
Status verify (const std::string& file, const ModelFile&);
}
