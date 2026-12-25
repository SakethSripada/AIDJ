#include "XmlReader.h"
#include "base/Text.h"
#include "library/Files.h"
#include <algorithm>
#include <cmath>
#include <expat.h>
#include <fstream>
#include <locale>
#include <memory>
#include <sstream>
#include <utf8proc.h>
#include <vector>

namespace spritz::library
{
namespace
{
/** Replaces in place what isn't allowed, and returns how many bytes are complete: the end of a piece can be in
    the middle of a character. */
std::size_t clean (char* text, std::size_t size, bool isLast)
{
    std::size_t at = 0;
    while (at < size)
    {
        const auto first = (unsigned char) text[at];
        if (first < 0x80)
        {
            if (first < 0x20 && first != '\t' && first != '\n' && first != '\r') text[at] = '?';
            ++at;
            continue;
        }

        utf8proc_int32_t codepoint = 0;
        const auto length = utf8proc_iterate ((const utf8proc_uint8_t*) text + at, (utf8proc_ssize_t) (size - at), &codepoint);
        if (length > 0 && codepoint != 0xfffe && codepoint != 0xffff) { at += (std::size_t) length; continue; }
        if (length <= 0 && ! isLast && size - at < 4) return at;
        text[at++] = '?';
    }
    return size;
}

/** Some standard libraries also take the b of "128bpm" for a digit, and then give up. */
std::string_view numberAtStart (std::string_view text)
{
    std::size_t at = 0;
    const auto digits = [&] { const auto start = at; while (at < text.size() && text[at] >= '0' && text[at] <= '9') ++at; return at > start; };
    const auto oneOf = [&] (std::string_view allowed)
    {
        if (at >= text.size() || allowed.find (text[at]) == std::string_view::npos) return false;
        ++at;
        return true;
    };

    while (oneOf (" ")) {}
    oneOf ("+-");
    digits();
    oneOf (".");
    digits();
    const auto end = at;
    if (! oneOf ("eE")) return text.substr (0, end);
    oneOf ("+-");
    return text.substr (0, digits() ? at : end);
}

struct Context { XmlHandler& handler; };
}

double toReal (std::string_view text, double otherwise)
{
    std::istringstream stream { std::string (numberAtStart (text)) };
    stream.imbue (std::locale::classic());
    double value = 0;
    return stream >> value && std::isfinite (value) ? value : otherwise;
}

int toInt (std::string_view text, int otherwise)
{
    long long value = 0;
    std::size_t at = 0;
    while (at < text.size() && text[at] == ' ') ++at;
    const auto isNegative = at < text.size() && text[at] == '-';
    if (isNegative) ++at;
    const auto start = at;
    for (; at < text.size() && text[at] >= '0' && text[at] <= '9'; ++at)
        if ((value = value * 10 + (text[at] - '0')) > 2'000'000'000) return otherwise;
    return at > start ? (int) (isNegative ? -value : value) : otherwise;
}

std::string_view Attributes::operator() (std::string_view name) const
{
    for (auto** pair = pairs; pair != nullptr && *pair != nullptr; pair += 2)
        if (name == pair[0]) return pair[1];
    return {};
}

Status readXml (const std::string& file, XmlHandler& handler, const std::function<bool (double)>& keepGoing)
{
    std::ifstream stream (toPath (file), std::ios::binary);
    if (! stream) return Error { quoteText (file) + " can't be read." };
    std::error_code ignored;
    const auto fileSize = std::max<std::uintmax_t> (1, std::filesystem::file_size (toPath (file), ignored));

    const std::unique_ptr<std::remove_pointer_t<XML_Parser>, decltype (&XML_ParserFree)> parser (XML_ParserCreate ("UTF-8"), XML_ParserFree);
    if (parser == nullptr) return Error { "There isn't enough memory." };

    Context context { handler };
    XML_SetUserData (parser.get(), &context);
    XML_SetElementHandler (parser.get(),
        [] (void* user, const char* name, const char** attributes) { ((Context*) user)->handler.start (name, Attributes (attributes)); },
        [] (void* user, const char* name)                          { ((Context*) user)->handler.end (name); });

    std::vector<char> buffer (1 << 16);
    std::size_t held = 0;
    double total = 0;

    for (;;)
    {
        stream.read (buffer.data() + held, (std::streamsize) (buffer.size() - held));
        const auto got = (std::size_t) stream.gcount();
        const auto isLast = got == 0;
        const auto size = held + got;
        const auto complete = clean (buffer.data(), size, isLast);

        if (XML_Parse (parser.get(), buffer.data(), (int) complete, isLast ? 1 : 0) == XML_STATUS_ERROR)
            return Error { quoteText (file) + " is damaged at line " + std::to_string (XML_GetCurrentLineNumber (parser.get())) + " ("
                           + XML_ErrorString (XML_GetErrorCode (parser.get())) + ")." };
        if (isLast) return Ok();

        held = size - complete;
        std::copy_n (buffer.data() + complete, held, buffer.data());
        total += (double) got;
        if (keepGoing && ! keepGoing (std::min (1.0, total / (double) fileSize))) return Error { "Reading was stopped." };
    }
}
}
