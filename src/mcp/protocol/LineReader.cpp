#include "LineReader.h"
#include <utility>

namespace spritz::mcp
{
void LineReader::push (std::string_view bytes)
{
    for (auto end = bytes.find ('\n'); end != std::string_view::npos; end = bytes.find ('\n'))
    {
        append (bytes.substr (0, end));
        bytes.remove_prefix (end + 1);
        finish();
    }

    append (bytes);
}

void LineReader::append (std::string_view bytes)
{
    if (isSkipping) return;

    if (partial.size() + bytes.size() > maxMessageBytes)
    {
        isSkipping = true;
        partial = {};
        onTooLong();
        return;
    }

    partial += bytes;
}

void LineReader::finish()
{
    isSkipping = false;
    const auto line = std::exchange (partial, {});
    if (line.find_first_not_of (" \t\r") != std::string::npos) onLine (line);
}
}
