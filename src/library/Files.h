#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

/** Paths are UTF-8 everywhere in the library; the standard library wants them in its own form on Windows. */
namespace spritz::library
{
std::filesystem::path toPath (std::string_view utf8);
std::string fromPath (const std::filesystem::path&);

bool fileExists (const std::string& path);
bool isAudioFile (const std::filesystem::path&);
std::string fileName (std::string_view path);       // without folders
std::string fileStem (std::string_view path);       // and without the extension

/** Files as they are, and the audio files in folders and the folders in them. What can't be read is
    skipped. In alphabetical order within each folder, and each file once. */
std::vector<std::string> audioFilesIn (const std::vector<std::string>& paths);

/** The same for all ways to write one path: macOS stores accents apart from their letters, and there and on
    Windows upper and lower case are the same file. */
std::string pathKey (std::string_view path);
bool isInFolder (std::string_view path, std::string_view folder);       // or in a folder in it

/** What comes after a percent sign in the addresses of files. A plus stays one. */
std::string percentDecoded (std::string_view);
/** The path in file://localhost/D:/Music/x.mp3 and its like; a plain path stays as it is. */
std::string pathFromUrl (std::string_view);
}
