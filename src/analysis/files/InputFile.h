#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace spritz::analysis
{
/** Paths are UTF-8 in the whole program, which Windows has to be told. */
std::filesystem::path toPath (const std::string& utf8);

/** A file being read. Decoders get their bytes from here rather than from a path, so that names in any
    script work, and none of them can be talked into opening something else. */
class InputFile
{
public:
    explicit InputFile (const std::string& utf8Path);

    bool isOpen() const                     { return stream.is_open(); }
    std::int64_t size() const               { return length; }
    std::int64_t position() const           { return at; }

    std::size_t read (void* target, std::size_t bytes);     // fewer at the end
    bool seek (std::int64_t position);                      // false outside the file
    std::vector<unsigned char> readAll();

private:
    std::ifstream stream;
    std::int64_t length = 0, at = 0;
};
}
