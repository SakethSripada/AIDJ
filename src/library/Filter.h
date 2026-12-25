#pragma once

#include "library/Catalog.h"
#include <limits>

/** The language of search(), as conditions that a track has to meet. All of them have to hold. */
namespace spritz::library
{
enum class Number : std::uint8_t { bpm, energy, year, rating, plays, seconds, daysSinceAdded, daysSincePlayed, addedAt, playedAt };
enum class Trait : std::uint8_t { played, stems, vocals, analyzed, missing, locked };

/** Text to look for, folded. */
struct Wanted
{
    explicit Wanted (std::string foldedText);
    bool isIn (std::string_view) const;

    std::string text;

private:
    /** The place of its rarest letter. Looking for that instead of the first one is several times faster. */
    std::size_t anchor = 0;
};

struct Condition
{
    enum class Kind : std::uint8_t { words, field, number, closeTempo, sameKey, matchingKey, trait, crate } kind = Kind::words;
    bool isExcluded = false;

    std::vector<Wanted> texts;                  // any of them is enough
    Field field = Field::title;
    Number number = Number::bpm;
    double low = -std::numeric_limits<double>::infinity(), high = std::numeric_limits<double>::infinity();
    std::vector<Key> keys;
    Trait trait = Trait::played;
    bool isWanted = true;
};

struct Filter
{
    std::vector<Condition> conditions;
    std::vector<std::string> notices;
};

/** Never fails, because people see results while they type: a filter that isn't known, or whose value makes no
    sense, is searched for as a word, and a notice says so. One without a value yet, such as "bpm=", is ignored. */
Filter parseFilter (std::string_view text);

/** Everything but conditions of the kind `crate`, which need the crates. */
/** `now` is what ages are counted from. */
bool meets (const Entry&, const Condition&, std::int64_t now);
}
