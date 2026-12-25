#pragma once

#include <algorithm>
#include <cctype>
#include <string>
#include <string_view>

namespace spritz
{
/** Text from a project, such as a track name, as one quoted word on one line. Replies to
    agents show names this way so that a name can't pass for part of the reply. */
inline std::string quoteText (std::string_view text)
{
    std::string result = "\"";

    for (const char c : text)
    {
        if (c == '"' || c == '\\')                          result += '\\';
        result += (unsigned char) c < 0x20 || c == 0x7f ? ' ' : c;
    }

    return result + "\"";
}

/** At most a line's worth of a long text, for lists and histories. Doesn't cut a character in two. */
inline std::string shortened (std::string_view text, std::size_t longest = 60)
{
    if (text.size() <= longest) return std::string (text);
    while (longest > 0 && ((unsigned char) text[longest] & 0xc0) == 0x80) --longest;
    return std::string (text.substr (0, longest)) + "...";
}

/** A value such as -4dB, 4/4 or F#m as it is, and anything longer than one plain word quoted. */
inline std::string quoteUnlessWord (std::string_view text)
{
    const bool isWord = ! text.empty() && std::all_of (text.begin(), text.end(), [] (unsigned char c)
                                                       { return std::isalnum (c) || std::string_view ("#/.,+-%_").find ((char) c) != std::string_view::npos; });
    return isWord ? std::string (text) : quoteText (text);
}
}
