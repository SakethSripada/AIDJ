#include "Home.h"
#include <cstdlib>
#include <filesystem>

namespace spritz::host
{
namespace fs = std::filesystem;

namespace
{
fs::path pathOf (const std::string& utf8)                   { return std::u8string (utf8.begin(), utf8.end()); }

std::string textOf (const fs::path& path)
{
    const auto text = path.u8string();
    return { text.begin(), text.end() };
}

/** The same folder as the application's. */
std::string usualHome()
{
    const auto variable = [] (const char* name) { const auto* value = std::getenv (name); return fs::path (value != nullptr ? value : ""); };
    if (const auto wanted = variable ("SPRITZ_DJ_HOME"); wanted.is_absolute()) return textOf (wanted);
   #if defined (_WIN32)
    const auto base = variable ("APPDATA");
   #elif defined (__APPLE__)
    const auto base = variable ("HOME").empty() ? fs::path() : variable ("HOME") / "Library" / "Application Support";
   #else
    const auto base = ! variable ("XDG_CONFIG_HOME").empty() ? variable ("XDG_CONFIG_HOME") : variable ("HOME").empty() ? fs::path() : variable ("HOME") / ".config";
   #endif
    return base.empty() ? "" : textOf (base / "Spritz DJ");
}
}

std::string join (const std::string& folder, const std::string& name)       { return textOf (pathOf (folder) / pathOf (name)); }

Result<std::string> homeFolder (const std::string& wanted)
{
    std::error_code problem;
    const auto folder = wanted.empty() ? usualHome() : textOf (fs::absolute (pathOf (wanted), problem));
    if (folder.empty()) return Error { "there is no home folder; name one with --home" };
    fs::create_directories (pathOf (folder), problem);
    if (! fs::is_directory (pathOf (folder), problem)) return Error { "can't make the folder " + folder };
    return folder;
}

session::Options optionsFor (const std::string& home, const std::string& program)
{
    session::Options options;
    options.libraryFile = join (home, "Library.db");
    options.cacheFolder = join (home, "Cache");
    options.modelFolder = join (home, "Models");
    options.recordingFolder = join (home, "Recordings");

    std::error_code problem;
    const auto beside = fs::absolute (pathOf (program), problem).parent_path() / "Samples";
    options.sampleFolder = fs::is_directory (beside, problem) ? textOf (beside) : join (home, "Samples");
    return options;
}
}
