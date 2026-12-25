#pragma once

#include <string>
#include <string_view>

namespace spritz::library
{
/** Text as search compares it: small letters, no accents, no apostrophes. "Beyoncé's" becomes "beyonces". */
std::string folded (std::string_view);

/** Each accent joined with its letter (NFC). Text that isn't UTF-8 stays as it is. */
std::string composed (std::string_view);

bool isUtf8 (std::string_view);
std::string fromLatin1 (std::string_view);      // Windows-1252, which is what old files without UTF-8 use
std::string fromUtf16BigEndian (std::string_view bytes);
}
