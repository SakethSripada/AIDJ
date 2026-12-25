#include "Filter.h"
#include "Folding.h"
#include "base/Text.h"
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstring>

namespace spritz::library
{
namespace
{
constexpr double day = 86400, forever = std::numeric_limits<double>::infinity();

/** One piece of the text: a word, or a name, a comparison and a value. */
struct Token
{
    bool isExcluded = false, isQuoted = false;
    std::string text;                           // as it was typed, without a minus and quotes
    std::string name, comparison, value;        // empty for words
};

bool isSpace (char c)                           { return c == ' ' || (c >= '\t' && c <= '\r'); }

/** Up to the closing quote or, if that hasn't been typed yet, the end. */
std::string quoted (std::string_view text, std::size_t& at)
{
    const auto quote = text[at++];
    const auto end = std::min (text.find (quote, at), text.size());
    std::string inside (text.substr (at, end - at));
    at = std::min (end + 1, text.size());
    return inside;
}

std::vector<Token> tokensOf (std::string_view text)
{
    std::vector<Token> tokens;

    for (std::size_t at = 0;;)
    {
        while (at < text.size() && isSpace (text[at])) ++at;
        if (at >= text.size()) return tokens;

        Token token;
        if (text[at] == '-' && at + 1 < text.size() && ! isSpace (text[at + 1])) { token.isExcluded = true; ++at; }

        if (text[at] == '"')
        {
            token.isQuoted = true;
            token.text = quoted (text, at);
            tokens.push_back (std::move (token));
            continue;
        }

        const auto start = at;
        while (at < text.size() && std::isalpha ((unsigned char) text[at])) ++at;
        const auto nameEnd = at;
        while (at < text.size() && std::string_view ("=~<>:").find (text[at]) != std::string_view::npos && at - nameEnd < 2) ++at;

        if (nameEnd > start && at > nameEnd)
        {
            token.name = folded (text.substr (start, nameEnd - start));
            token.comparison = text.substr (nameEnd, at - nameEnd);
            if (at < text.size() && (text[at] == '"' || text[at] == '\'')) token.value = quoted (text, at);
            else while (at < text.size() && ! isSpace (text[at])) token.value += text[at++];
        }

        while (at < text.size() && ! isSpace (text[at])) ++at;
        token.text = text.substr (start, at - start);
        tokens.push_back (std::move (token));
    }
}

template <class T, std::size_t size>
const T* lookUp (const std::array<std::pair<std::string_view, T>, size>& table, std::string_view name)
{
    const auto found = std::find_if (table.begin(), table.end(), [&] (auto& row) { return row.first == name; });
    return found != table.end() ? &found->second : nullptr;
}

constexpr std::array<std::pair<std::string_view, Field>, 12> fieldNames
{{
    { "title", Field::title }, { "artist", Field::artist }, { "album", Field::album }, { "genre", Field::genre }, { "label", Field::label },
    { "comment", Field::comment }, { "tag", Field::tags }, { "tags", Field::tags }, { "file", Field::file }, { "filename", Field::file },
    { "name", Field::title }, { "style", Field::genre }
}};

constexpr std::array<std::pair<std::string_view, Number>, 13> numberNames
{{
    { "bpm", Number::bpm }, { "tempo", Number::bpm }, { "energy", Number::energy }, { "year", Number::year }, { "rating", Number::rating },
    { "stars", Number::rating }, { "plays", Number::plays }, { "duration", Number::seconds }, { "length", Number::seconds },
    { "time", Number::seconds }, { "added", Number::daysSinceAdded }, { "played", Number::daysSincePlayed }, { "lastplayed", Number::daysSincePlayed }
}};

constexpr std::array<std::pair<std::string_view, Trait>, 9> traitNames
{{
    { "played", Trait::played }, { "stems", Trait::stems }, { "vocals", Trait::vocals }, { "vocal", Trait::vocals },
    { "analyzed", Trait::analyzed }, { "analysed", Trait::analyzed }, { "missing", Trait::missing }, { "locked", Trait::locked }, { "gridlocked", Trait::locked }
}};

std::optional<bool> yesOrNo (std::string_view text)
{
    if (text == "yes" || text == "true" || text == "1") return true;
    if (text == "no" || text == "false" || text == "0" || text == "never") return false;
    return {};
}

/** A number, and half a step of the last digit that was given: 128 means everything that is shown as 128. */
struct Value { double number = 0, tolerance = 0; };

std::optional<Value> plainNumber (std::string_view text)
{
    // Not std::from_chars, which Apple's library doesn't have for fractions, nor strtod, which follows the locale.
    double number = 0, step = 1;
    int digits = 0;
    bool isFraction = false;

    for (const auto c : text)
    {
        if (c == '.' && ! isFraction)       { isFraction = true; continue; }
        if (c < '0' || c > '9' || ++digits > 15) return {};
        number = number * 10 + (c - '0');
        if (isFraction) step *= 10;
    }

    if (digits == 0) return {};
    return Value { number / step, 0.5 / step };
}

/** 5:30, 5m or 330s. A small number without a unit means minutes. */
std::optional<Value> duration (std::string_view text)
{
    if (const auto colon = text.find (':'); colon != std::string_view::npos)
    {
        const auto minutes = plainNumber (text.substr (0, colon)), seconds = plainNumber (text.substr (colon + 1));
        if (! minutes || ! seconds) return {};
        return Value { minutes->number * 60 + seconds->number, 0.5 };
    }

    const auto unit = text.empty() ? ' ' : text.back();
    const auto value = plainNumber (unit == 'm' || unit == 's' ? text.substr (0, text.size() - 1) : text);
    if (! value) return {};
    const auto isMinutes = unit == 'm' || (unit != 's' && value->number <= 20);
    return isMinutes ? Value { value->number * 60, value->tolerance * 60 } : *value;
}

/** An age such as 30d, 2w, 6m or 1y, in days. */
std::optional<Value> age (std::string_view text)
{
    constexpr std::array<std::pair<char, double>, 5> units {{ { 'h', 1.0 / 24 }, { 'd', 1 }, { 'w', 7 }, { 'm', 30.44 }, { 'y', 365.25 } }};
    double days = 1;
    for (const auto& [letter, length] : units)
        if (text.ends_with (letter)) { days = length; text.remove_suffix (1); break; }

    const auto value = plainNumber (text);
    if (! value) return {};
    return Value { value->number * days, 0 };
}

/** 2026-12-24 as Unix seconds, with a tolerance that covers the whole day. */
std::optional<Value> date (std::string_view text)
{
    if (text.size() != 10 || text[4] != '-' || text[7] != '-') return {};
    const auto year = plainNumber (text.substr (0, 4)), month = plainNumber (text.substr (5, 2)), dayOfMonth = plainNumber (text.substr (8, 2));
    if (! year || ! month || ! dayOfMonth) return {};

    const std::chrono::year_month_day given { std::chrono::year ((int) year->number), std::chrono::month ((unsigned) month->number),
                                              std::chrono::day ((unsigned) dayOfMonth->number) };
    if (! given.ok()) return {};
    const auto start = (double) std::chrono::sys_seconds (std::chrono::sys_days (given)).time_since_epoch().count();
    return Value { start + day / 2, day / 2 };
}

std::optional<Value> valueOf (Number number, std::string_view text)
{
    switch (number)
    {
        case Number::seconds:           return duration (text);
        case Number::daysSinceAdded:
        case Number::daysSincePlayed:   return age (text);
        case Number::addedAt:
        case Number::playedAt:          return date (text);
        default:                        return plainNumber (text);
    }
}

/** How far a limit reaches past its number. Energy is shown without decimals, so "up to 8" includes the 8.3
    that is shown as 8, and a date is a whole day. Otherwise limits are meant as they are. */
double reachOf (Number number, const Value& value)
{
    const auto isRounded = number == Number::energy || number == Number::addedAt || number == Number::playedAt;
    return isRounded ? value.tolerance : std::min (value.tolerance, 0.05);
}

/** Fills in the limits from "128", "122..128", "122-128", "122.." or "..128". */
bool readLimits (Condition& c, std::string_view comparison, std::string_view text)
{
    if (comparison.starts_with ('<') || comparison.starts_with ('>'))
    {
        const auto value = valueOf (c.number, text);
        if (! value) return false;
        const auto reach = comparison.size() == 1 ? -std::max (reachOf (c.number, *value), 1e-9) : reachOf (c.number, *value);
        if (comparison[0] == '>')   c.low = value->number - reach;
        else                        c.high = value->number + reach;
        return true;
    }

    const auto isDate = c.number == Number::addedAt || c.number == Number::playedAt;
    auto separator = text.find ("..");
    auto separatorLength = std::size_t (2);
    if (separator == std::string_view::npos && ! isDate) { separator = text.find ('-', 1); separatorLength = 1; }

    if (separator == std::string_view::npos)
    {
        const auto value = valueOf (c.number, text);
        if (! value) return false;

        const auto isAge = c.number == Number::daysSinceAdded || c.number == Number::daysSincePlayed;
        auto reach = value->tolerance;
        if (comparison == "~") reach = c.number == Number::year ? 2 : c.number == Number::seconds ? 30 : std::max (1.0, reach);
        c.low = isAge ? 0 : value->number - reach;          // added=7d: within the last seven days
        c.high = isAge ? value->number : value->number + reach - 1e-9;
        return true;
    }

    const auto first = text.substr (0, separator), last = text.substr (separator + separatorLength);
    const auto from = valueOf (c.number, first), to = valueOf (c.number, last);
    if ((! from && ! first.empty()) || (! to && ! last.empty())) return false;

    const auto isReversed = from && to && from->number > to->number;
    const auto& smaller = isReversed ? to : from;
    const auto& larger = isReversed ? from : to;
    if (smaller)    c.low = smaller->number - reachOf (c.number, *smaller);
    if (larger)     c.high = larger->number + reachOf (c.number, *larger);
    return true;
}

std::vector<Wanted> alternatives (std::string_view text)
{
    std::vector<Wanted> result;
    while (! text.empty())
    {
        const auto end = std::min (text.find ('|'), text.size());
        if (end > 0) result.emplace_back (folded (text.substr (0, end)));
        text.remove_prefix (std::min (end + 1, text.size()));
    }
    return result;
}

enum class Reading : std::uint8_t { understood, unknownName, badValue };

Reading read (const Token& token, Condition& c)
{
    const auto isLoose = token.comparison.find ('~') != std::string::npos;
    const auto comparison = isLoose ? "~" : token.comparison;
    const auto small = folded (token.value);

    if (const auto* trait = lookUp (traitNames, token.name))
        if (const auto wanted = yesOrNo (small))
        {
            c.kind = Condition::Kind::trait;
            c.trait = *trait;
            c.isWanted = *wanted;
            return Reading::understood;
        }

    if (const auto* number = lookUp (numberNames, token.name))
    {
        c.kind = Condition::Kind::number;
        c.number = *number;

        const auto isAge = c.number == Number::daysSinceAdded || c.number == Number::daysSincePlayed;
        if (isAge && small.size() >= 10 && small.find ('-') != std::string::npos)
            c.number = c.number == Number::daysSinceAdded ? Number::addedAt : Number::playedAt;

        if (! readLimits (c, comparison, small)) return Reading::badValue;
        if (isLoose && c.number == Number::bpm && small.find ("..") == std::string::npos)
        {
            c.kind = Condition::Kind::closeTempo;
            c.low = (c.low + c.high) / 2;
        }
        return Reading::understood;
    }

    if (token.name == "key")
    {
        c.kind = isLoose ? Condition::Kind::matchingKey : Condition::Kind::sameKey;
        for (std::string_view rest = token.value; ! rest.empty();)
        {
            const auto end = std::min (rest.find ('|'), rest.size());
            const auto key = Key::parse (rest.substr (0, end));
            if (! key) return Reading::badValue;
            c.keys.push_back (*key);
            rest.remove_prefix (std::min (end + 1, rest.size()));
        }
        return c.keys.empty() ? Reading::badValue : Reading::understood;
    }

    if (token.name == "crate" || token.name == "playlist")
    {
        c.kind = Condition::Kind::crate;
        c.texts = { Wanted (small) };
        return Reading::understood;
    }

    if (const auto* field = lookUp (fieldNames, token.name))
    {
        c.kind = Condition::Kind::field;
        c.field = *field;
        c.texts = alternatives (token.value);
        return c.texts.empty() ? Reading::badValue : Reading::understood;
    }

    return lookUp (traitNames, token.name) != nullptr ? Reading::badValue : Reading::unknownName;
}

double numberOf (const Entry& e, Number number, std::int64_t now)
{
    constexpr auto unknown = std::numeric_limits<double>::quiet_NaN();
    const auto& t = *e.track;

    switch (number)
    {
        case Number::bpm:               return e.bpm > 0 ? e.bpm : unknown;
        case Number::energy:            return e.energy > 0 ? e.energy : unknown;
        case Number::year:              return t.year > 0 ? t.year : unknown;
        case Number::rating:            return t.rating;
        case Number::plays:             return t.playCount;
        case Number::seconds:           return t.seconds > 0 ? t.seconds : unknown;
        case Number::daysSinceAdded:    return (double) (now - t.addedAt) / day;
        case Number::daysSincePlayed:   return t.lastPlayedAt > 0 ? (double) (now - t.lastPlayedAt) / day : forever;
        case Number::addedAt:           return (double) t.addedAt;
        case Number::playedAt:          return t.lastPlayedAt > 0 ? (double) t.lastPlayedAt : unknown;
    }
    return unknown;
}

bool hasTrait (const Entry& e, Trait trait, bool wanted)
{
    const auto& t = *e.track;
    // Less than a twentieth sung is a shout here and there, which nobody would call vocals.
    if (trait == Trait::vocals) return e.vocals >= 0 && (e.vocals >= 0.05f) == wanted;

    const auto has = trait == Trait::played   ? t.playCount > 0 || t.lastPlayedAt > 0
                   : trait == Trait::stems    ? t.hasStems
                   : trait == Trait::analyzed ? t.analysis != nullptr
                   : trait == Trait::missing  ? t.isMissing
                                              : t.gridIsLocked;
    return has == wanted;
}

/** As far as a tempo can be stretched before it starts to show. */
bool isCloseTo (double bpm, double wanted)      { return std::abs (bpm / wanted - 1) <= 0.06; }

bool holds (const Entry& e, const Condition& c, std::int64_t now)
{
    const auto containsOneOf = [&] (std::string_view text)
    {
        return std::any_of (c.texts.begin(), c.texts.end(), [&] (auto& wanted) { return wanted.isIn (text); });
    };

    switch (c.kind)
    {
        case Condition::Kind::words:        return containsOneOf (e.text);
        case Condition::Kind::field:        return containsOneOf (e.field (c.field));
        case Condition::Kind::number:       { const auto n = numberOf (e, c.number, now); return n >= c.low && n <= c.high; }
        case Condition::Kind::closeTempo:   return isCloseTo (e.bpm, c.low) || isCloseTo (e.bpm * 2, c.low) || isCloseTo (e.bpm / 2, c.low);
        case Condition::Kind::sameKey:      return e.key && std::find (c.keys.begin(), c.keys.end(), *e.key) != c.keys.end();
        case Condition::Kind::matchingKey:  return e.key && std::any_of (c.keys.begin(), c.keys.end(), [&] (auto& k) { return isCompatible (*e.key, k); });
        case Condition::Kind::trait:        return hasTrait (e, c.trait, c.isWanted);
        case Condition::Kind::crate:        break;
    }
    return true;
}
}

Wanted::Wanted (std::string foldedText) : text (std::move (foldedText))
{
    constexpr std::string_view commonFirst = " eaionrstlduhcmpgbyfvkwxzjq";
    std::size_t bestRank = 0;
    for (std::size_t i = 0; i < text.size(); ++i)
        if (const auto rank = std::min (commonFirst.find (text[i]), commonFirst.size()); rank > bestRank) { bestRank = rank; anchor = i; }
}

bool Wanted::isIn (std::string_view place) const
{
    if (text.empty()) return true;

    for (auto at = anchor; at < place.size(); ++at)
    {
        const auto* found = (const char*) std::memchr (place.data() + at, text[anchor], place.size() - at);
        if (found == nullptr) return false;
        at = (std::size_t) (found - place.data());
        if (place.substr (at - anchor, text.size()) == text) return true;
    }
    return false;
}

Filter parseFilter (std::string_view text)
{
    Filter filter;

    for (auto& token : tokensOf (text))
    {
        Condition c;
        c.isExcluded = token.isExcluded;

        if (! token.name.empty() && ! token.isQuoted)
        {
            Condition parsed = c;
            const auto isUnfinished = token.value.empty();
            const auto reading = read (token, parsed);

            if (reading == Reading::understood && ! isUnfinished)       { filter.conditions.push_back (std::move (parsed)); continue; }
            if (reading != Reading::unknownName && isUnfinished)        continue;

            filter.notices.push_back (reading == Reading::badValue
                ? quoteText (token.value) + " is no value for " + token.name + ", so " + quoteText (token.text) + " was searched for as a word"
                : "There is no filter " + quoteText (token.name) + ", so " + quoteText (token.text) + " was searched for as a word");
        }

        c.texts = { Wanted (folded (token.text)) };
        if (! c.texts[0].text.empty()) filter.conditions.push_back (std::move (c));
    }

    // Comparing numbers is quicker than looking through text, and usually leaves fewer tracks to look through.
    std::stable_partition (filter.conditions.begin(), filter.conditions.end(), [] (auto& c)
                           { return c.kind != Condition::Kind::words && c.kind != Condition::Kind::field; });
    return filter;
}

bool meets (const Entry& entry, const Condition& condition, std::int64_t now)
{
    return holds (entry, condition, now) != condition.isExcluded;
}
}
