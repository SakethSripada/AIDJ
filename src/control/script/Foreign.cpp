#include "Foreign.h"
#include "base/Text.h"
#include <algorithm>

namespace spritz::control
{
namespace
{
std::string harmless (std::string_view text, std::size_t longest)
{
    std::string plain;

    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const auto c = (unsigned char) text[i];
        const auto next = i + 1 < text.size() ? (unsigned char) text[i + 1] : 0;
        const auto third = i + 2 < text.size() ? (unsigned char) text[i + 2] : 0;

        // Control characters, and those of Unicode that begin a line, are invisible or turn the direction of writing.
        const bool isSecondControl = c == 0xc2 && next >= 0x80 && next < 0xa0;
        const bool isInvisible = c == 0xe2 && ((next == 0x80 && ((third >= 0x8b && third <= 0x8f) || (third >= 0xa8 && third <= 0xae)))
                                               || (next == 0x81 && third >= 0xa0 && third <= 0xaf));
        // The tag characters U+E0000 to U+E007F, which show nothing but are read by models.
        const bool isTag = c == 0xf3 && next == 0xa0;

        if (isSecondControl)        i += 1;
        else if (isInvisible)       i += 2;
        else if (isTag)             i += 3;
        else                        { plain += c < 0x20 || c == 0x7f ? ' ' : (char) c; continue; }
        if (plain.empty() || plain.back() != ' ') plain += ' ';
    }

    return shortened (plain, longest);
}
}

std::string oneLine (std::string_view text, std::size_t longest)
{
    auto plain = harmless (text, longest);
    std::replace (plain.begin(), plain.end(), '"', '\'');
    return plain;
}

std::string foreign (std::string_view text, std::size_t longest)    { return quoteText (harmless (text, longest)); }
std::string shown (std::string_view text)                           { return "'" + oneLine (text, 40) + "'"; }
}
