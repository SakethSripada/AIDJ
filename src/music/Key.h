#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace spritz
{
/** A major or minor key. */
struct Key
{
    int tonic = 0;                              // 0 is C
    bool isMinor = false;

    bool operator== (const Key&) const = default;

    Key transposed (int semitones) const;
    Key relative() const;                       // A minor for C major, and back

    int wheelNumber() const;                    // 1 to 12, as on the Camelot wheel
    std::string camelot() const;                // "8A"
    std::string name() const;                   // "Am", "F#"

    /** Reads "8A", "Am", "A minor", "F#m", "Gbmaj", "1m" and "1d" (Open Key), and the like. */
    static std::optional<Key> parse (std::string_view);
};

/** How well two keys sound together, and what to do about it. */
enum class KeyRelation { same, relative, fifth, wholeTone, semitone, far };
KeyRelation relationBetween (Key from, Key to);
std::string_view describe (KeyRelation);

/** The relations that can be layered for as long as one likes. */
inline bool isCompatible (Key a, Key b)
{
    const auto r = relationBetween (a, b);
    return r == KeyRelation::same || r == KeyRelation::relative || r == KeyRelation::fifth;
}

/** The smallest shift, at most `limit` semitones either way, that makes `moving` compatible with
    `fixed`. Between equal ones it prefers the same key. Nothing if there is none. */
std::optional<int> shiftToMatch (Key moving, Key fixed, int limit = 2);
}
