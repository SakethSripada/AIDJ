#include "Files.h"
#include "Folding.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <unordered_set>

namespace spritz::library
{
namespace
{
bool hasDrive (std::string_view path)
{
    return path.size() >= 2 && std::isalpha ((unsigned char) path[0]) && path[1] == ':';
}

int hexDigit (char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

void collect (const std::filesystem::path& folder, std::vector<std::string>& files)
{
    std::error_code problem;
    using std::filesystem::directory_options;
    std::vector<std::filesystem::path> found;

    // Links to folders aren't followed: one that points upward would never end.
    for (std::filesystem::recursive_directory_iterator at (folder, directory_options::skip_permission_denied, problem), end;
         ! problem && at != end; at.increment (problem))
    {
        std::error_code ignored;
        const auto isHidden = fromPath (at->path().filename()).starts_with ('.');      // also "._x.mp3" from macOS

        if (at->is_directory (ignored))                                                 { if (isHidden) at.disable_recursion_pending(); }
        else if (! isHidden && isAudioFile (at->path()) && at->is_regular_file (ignored)) found.push_back (at->path());
    }

    std::sort (found.begin(), found.end());
    for (auto& path : found) files.push_back (fromPath (path));
}
}

std::filesystem::path toPath (std::string_view utf8)
{
   #if defined (_WIN32)
    // The standard library throws for bytes that aren't UTF-8, which damaged playlists have.
    if (! isUtf8 (utf8)) return toPath (fromLatin1 (utf8));
   #endif
    return std::filesystem::path (std::u8string (utf8.begin(), utf8.end()));
}

std::string fromPath (const std::filesystem::path& path)
{
    const auto text = path.generic_u8string();
    return { text.begin(), text.end() };
}

bool fileExists (const std::string& path)
{
    // The system would stop at a zero and look for the file before it.
    if (path.find ('\0') != std::string::npos) return false;
    std::error_code problem;
    return std::filesystem::is_regular_file (toPath (path), problem);
}

bool isAudioFile (const std::filesystem::path& path)
{
    constexpr std::array<std::string_view, 12> known { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".ogg", ".oga", ".m4a", ".mp4", ".aac", ".alac", ".wave" };
    auto extension = fromPath (path.extension());
    for (auto& c : extension) c = (char) std::tolower ((unsigned char) c);
    return std::find (known.begin(), known.end(), extension) != known.end();
}

std::string fileName (std::string_view path)
{
    const auto slash = path.find_last_of ("/\\");
    return std::string (slash == std::string_view::npos ? path : path.substr (slash + 1));
}

std::string fileStem (std::string_view path)
{
    auto name = fileName (path);
    if (const auto dot = name.rfind ('.'); dot != std::string::npos && dot > 0) name.resize (dot);
    return name;
}

std::vector<std::string> audioFilesIn (const std::vector<std::string>& paths)
{
    std::vector<std::string> files;

    for (auto& given : paths)
    {
        std::error_code problem;
        const auto path = std::filesystem::absolute (toPath (given), problem).lexically_normal();
        if (std::filesystem::is_directory (path, problem))  collect (path, files);
        else                                                files.push_back (fromPath (path));
    }

    // A folder and a file in it can both have been chosen.
    std::unordered_set<std::string> seen;
    std::erase_if (files, [&] (auto& file) { return ! seen.insert (pathKey (file)).second; });
    return files;
}

bool isInFolder (std::string_view path, std::string_view folder)
{
    while (folder.ends_with ('/') || folder.ends_with ('\\')) folder.remove_suffix (1);
    return pathKey (path).starts_with (pathKey (folder) + "/");
}

std::string pathKey (std::string_view path)
{
    auto key = composed (path);

   #if defined (_WIN32)
    std::replace (key.begin(), key.end(), '\\', '/');
   #endif
   #if defined (_WIN32) || defined (__APPLE__)
    for (auto& c : key) if ((unsigned char) c < 0x80) c = (char) std::tolower ((unsigned char) c);
   #endif

    return key;
}

std::string percentDecoded (std::string_view text)
{
    std::string result;

    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const auto high = text[i] == '%' && i + 2 < text.size() ? hexDigit (text[i + 1]) : -1;
        const auto low = high >= 0 ? hexDigit (text[i + 2]) : -1;
        if (low >= 0)   { result += (char) (high * 16 + low); i += 2; }
        else            result += text[i];
    }

    return result;
}

std::string pathFromUrl (std::string_view text)
{
    constexpr std::string_view scheme = "file://";
    if (! text.starts_with (scheme)) return std::string (text);

    text.remove_prefix (scheme.size());
    if (text.starts_with ("localhost")) text.remove_prefix (9);
    auto path = percentDecoded (text);
    if (path.starts_with ('/') && hasDrive (std::string_view (path).substr (1))) path.erase (0, 1);
    return path;
}
}
