#include "InputFile.h"
#include <system_error>

namespace spritz::analysis
{
std::filesystem::path toPath (const std::string& utf8)
{
    return std::filesystem::path (std::u8string (utf8.begin(), utf8.end()));
}

InputFile::InputFile (const std::string& utf8Path)
{
    const auto path = toPath (utf8Path);
    std::error_code problem;
    if (! std::filesystem::is_regular_file (path, problem)) return;

    length = (std::int64_t) std::filesystem::file_size (path, problem);
    if (! problem) stream.open (path, std::ios::binary);
}

std::size_t InputFile::read (void* target, std::size_t bytes)
{
    stream.read (static_cast<char*> (target), (std::streamsize) bytes);
    const auto count = (std::size_t) stream.gcount();
    stream.clear();
    at += (std::int64_t) count;
    return count;
}

bool InputFile::seek (std::int64_t position)
{
    if (position < 0 || position > length || ! stream.seekg (position)) return false;
    at = position;
    return true;
}

std::vector<unsigned char> InputFile::readAll()
{
    std::vector<unsigned char> bytes ((std::size_t) length);
    seek (0);
    bytes.resize (read (bytes.data(), bytes.size()));
    return bytes;
}
}
