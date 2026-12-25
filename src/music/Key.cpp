#include "music/Key.h"
#include <array>
#include <cctype>
#include <utility>

namespace spritz
{
namespace
{
constexpr std::array<std::string_view, 12> majorNames { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
constexpr std::array<std::string_view, 12> minorNames { "Cm", "C#m", "Dm", "Ebm", "Em", "Fm", "F#m", "Gm", "G#m", "Am", "Bbm", "Bm" };

constexpr int wrapped (int value, int size)     { return ((value % size) + size) % size; }

/** 1 is one step around the circle of fifths. */
constexpr int majorTonicFor (int wheelNumber)   { return wrapped ((wheelNumber - 8) * 7, 12); }

Key fromWheel (int number, bool isMinor)
{
    const int major = majorTonicFor (number);
    return { isMinor ? wrapped (major - 3, 12) : major, isMinor };
}

std::string withoutSpaces (std::string_view text)
{
    std::string result;
    for (const char c : text)
        if (std::isspace ((unsigned char) c) == 0 && c != '-' && c != '_')
            result += c;
    return result;
}

std::string lowered (std::string_view text)
{
    std::string result (text);
    for (char& c : result) c = (char) std::tolower ((unsigned char) c);
    return result;
}

/** "8A", "8b", "1m", "1d". */
std::optional<Key> parseWheel (std::string_view text)
{
    std::size_t digits = 0;
    int number = 0;

    while (digits < text.size() && digits < 2 && std::isdigit ((unsigned char) text[digits]) != 0)
        number = number * 10 + (text[digits++] - '0');

    if (number < 1 || number > 12 || text.size() != digits + 1)
        return std::nullopt;

    switch (std::tolower ((unsigned char) text[digits]))
    {
        case 'a': return fromWheel (number, true);
        case 'b': return fromWheel (number, false);
        case 'm': return fromWheel (wrapped (number + 6, 12) + 1, true);        // Open Key starts at C, which is 8
        case 'd': return fromWheel (wrapped (number + 6, 12) + 1, false);
        default:  return std::nullopt;
    }
}

/** "Am", "F#", "Gb major", with the flat and sharp signs of Unicode too. */
std::optional<Key> parseName (std::string_view text)
{
    constexpr std::array<int, 7> semitones { 9, 11, 0, 2, 4, 5, 7 };            // A to G

    const int letter = std::toupper ((unsigned char) text.front()) - 'A';
    if (letter < 0 || letter > 6) return std::nullopt;

    int tonic = semitones[(std::size_t) letter];
    text.remove_prefix (1);

    constexpr std::array<std::pair<std::string_view, int>, 4> accidentals { { { "#", 1 }, { "\xe2\x99\xaf", 1 }, { "b", -1 }, { "\xe2\x99\xad", -1 } } };
    for (const auto& [sign, shift] : accidentals)
    {
        if (text.starts_with (sign))
        {
            tonic = wrapped (tonic + shift, 12);
            text.remove_prefix (sign.size());
            break;
        }
    }

    // A capital M alone means major.
    if (text.empty() || text == "M")    return Key { tonic, false };
    const auto mode = lowered (text);
    if (mode == "maj" || mode == "major" || mode == "dur")                      return Key { tonic, false };
    if (mode == "m" || mode == "min" || mode == "minor" || mode == "moll")      return Key { tonic, true };
    return std::nullopt;
}
}

Key Key::transposed (int semitones) const   { return { wrapped (tonic + semitones, 12), isMinor }; }
Key Key::relative() const                   { return { wrapped (tonic + (isMinor ? 3 : -3), 12), ! isMinor }; }

int Key::wheelNumber() const
{
    const int major = isMinor ? tonic + 3 : tonic;
    return wrapped (major * 7 + 7, 12) + 1;
}

std::string Key::camelot() const            { return std::to_string (wheelNumber()) + (isMinor ? "A" : "B"); }
std::string Key::name() const               { return std::string ((isMinor ? minorNames : majorNames)[(std::size_t) wrapped (tonic, 12)]); }

std::optional<Key> Key::parse (std::string_view given)
{
    const auto text = withoutSpaces (given);
    if (text.empty()) return std::nullopt;
    return std::isdigit ((unsigned char) text.front()) != 0 ? parseWheel (text) : parseName (text);
}

KeyRelation relationBetween (Key from, Key to)
{
    if (from == to)                                                 return KeyRelation::same;
    if (from.relative() == to)                                      return KeyRelation::relative;
    if (from.isMinor != to.isMinor)                                 return KeyRelation::far;

    switch (wrapped (to.tonic - from.tonic, 12))
    {
        case 5: case 7:     return KeyRelation::fifth;
        case 2: case 10:    return KeyRelation::wholeTone;
        case 1: case 11:    return KeyRelation::semitone;
        default:            return KeyRelation::far;
    }
}

std::string_view describe (KeyRelation relation)
{
    switch (relation)
    {
        case KeyRelation::same:         return "same key";
        case KeyRelation::relative:     return "relative key";
        case KeyRelation::fifth:        return "a fifth apart";
        case KeyRelation::wholeTone:    return "a whole tone apart";
        case KeyRelation::semitone:     return "a semitone apart";
        case KeyRelation::far:          break;
    }
    return "far apart";
}

std::optional<int> shiftToMatch (Key moving, Key fixed, int limit)
{
    if (isCompatible (moving, fixed)) return 0;

    for (int distance = 1; distance <= limit; ++distance)
    {
        for (const int shift : { -distance, distance })
            if (moving.transposed (shift) == fixed)
                return shift;

        for (const int shift : { -distance, distance })
            if (isCompatible (moving.transposed (shift), fixed))
                return shift;
    }

    return std::nullopt;
}
}
