#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

namespace spritz::library
{
/** Serato's own files, "database V2" and crates, are lists of records: four letters, a length, and the content,
    which can be records again. The first letter tells which kind of content it is. */
struct SeratoRecord
{
    std::string_view tag, content;

    std::string text() const;                   // of tags that begin with t or p
    std::uint32_t number() const;               // of tags that begin with u or s
    bool isSet() const                          { return ! content.empty() && content[0] != 0; }
};

/** Calls back for each record. After damage it goes on at the next record that is called `restart`, if there is
    one. Returns whether everything was in order. */
bool forEachRecord (std::string_view data, std::string_view restart, const std::function<void (const SeratoRecord&)>&);

std::uint32_t bigEndian32 (std::string_view bytes);                         // 0 if there are fewer than four

/** Standard base64. Line breaks are skipped, and it ends at the first thing that doesn't belong there. */
std::string fromBase64 (std::string_view);
}
