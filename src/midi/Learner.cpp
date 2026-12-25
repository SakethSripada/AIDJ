#include "Learner.h"
#include <algorithm>
#include <cstdlib>
#include <nlohmann/json.hpp>
#include <set>
#include <utility>

namespace spritz::midi
{
namespace
{
constexpr std::size_t mostValues = 400;
constexpr double silence = 0.25;                // after which a movement is over

bool all (const std::vector<int>& values, bool (*test) (int))   { return std::all_of (values.begin(), values.end(), test); }
bool any (const std::vector<int>& values, bool (*test) (int))   { return std::any_of (values.begin(), values.end(), test); }

int way (const std::vector<int>& values)
{
    int sum = 0;
    for (std::size_t i = 1; i < values.size(); ++i) sum += std::abs (values[i] - values[i - 1]);
    return sum;
}

/** Knobs with ends only send what is new. Steps come again and again with the same value. */
bool repeats (const std::vector<int>& values)
{
    const std::set<int> different (values.begin(), values.end());
    return values.size() >= 3 && different.size() * 3 <= values.size();
}

/** The encodings whose usual, small steps look like this. */
std::optional<Encoding> encodingOf (const std::vector<int>& v, bool& isCertain)
{
    if (! repeats (v)) return {};
    isCertain = true;

    if (all (v, [] (int x) { return x == 0 || x == 127; }) && any (v, [] (int x) { return x == 0; })) return Encoding::onOff;
    if (all (v, [] (int x) { return x > 48 && x < 80; }))
    {
        // A single step forward or, by sign and size, one back.
        isCertain = any (v, [] (int x) { return x < 64; });
        return Encoding::offset64;
    }

    const bool hasLow = any (v, [] (int x) { return x > 0 && x < 32; });
    if (all (v, [] (int x) { return (x > 0 && x < 32) || (x > 64 && x < 96); }) && hasLow && any (v, [] (int x) { return x > 64; }))
        return Encoding::signBit;

    if (! all (v, [] (int x) { return (x > 0 && x < 32) || x > 96; })) return {};
    isCertain = hasLow && any (v, [] (int x) { return x > 96; });

    // 127 is minus zero where 126 is one step back.
    const bool usesOnes = any (v, [] (int x) { return x == 126; }) && ! any (v, [] (int x) { return x == 127; });
    return usesOnes ? Encoding::onesComplement : Encoding::twosComplement;
}
}

void Learner::hear (const Message& m, double now)
{
    auto& h = heard[m.at];
    if (h.values.empty()) h.first = now;
    if (h.values.size() < mostValues) h.values.push_back (m.value);
    h.last = last = now;
}

std::optional<Learned> Learner::result (double now) const
{
    if (heard.empty()) return {};

    // Knobs send much more than buttons, so whatever sent most is what was meant.
    const auto isKnobLike = [] (const Address& a) { return ! a.isNote(); };
    const std::pair<const Address, Heard>* main = nullptr;
    for (auto& h : heard)
        if (main == nullptr || isKnobLike (h.first) > isKnobLike (main->first)
            || (isKnobLike (h.first) == isKnobLike (main->first) && h.second.values.size() > main->second.values.size()))
            main = &h;

    Learned r;
    r.at = main->first;
    const auto& values = main->second.values;

    const bool isPressAndRelease = values.size() >= 2 && values.size() <= 4 && all (values, [] (int v) { return v == 0 || v == 127; }) && values[0] != 0;
    if (r.at.isNote() || isPressAndRelease)
    {
        if (values.back() == 0 || now - last > 1) return r;
        return {};
    }

    if (now - last < silence || values.size() < 3) return {};
    if (r.at.isPitchBend())
    {
        r.kind = Learned::Kind::knob;
        return r;
    }

    r.kind = Learned::Kind::knob;

    // Another controller that spoke as often on the same channel is the other half of 14 bits. The one that goes the
    // shorter way is the upper half; the lower runs through all its values for each step of the upper.
    for (auto& [address, h] : heard)
    {
        if (address == r.at || address.status != r.at.status || h.values.size() < 3) continue;
        const auto more = std::max (h.values.size(), values.size()), less = std::min (h.values.size(), values.size());
        if (less * 2 < more) continue;

        const bool isUsualPair = std::abs (address.number - r.at.number) == 32;
        const bool otherIsLow = isUsualPair ? address.number > r.at.number : way (h.values) > way (values);
        r.low = otherIsLow ? address : r.at;
        if (! otherIsLow) r.at = address;
        return r;
    }

    if (const auto encoding = encodingOf (values, r.isCertain))
    {
        r.encoding = *encoding;
        r.isInverted = stepsOf (values.front(), *encoding) < 0;

        // Hands turn knobs by some ten clicks a second. Wheels send hundreds.
        const auto seconds = std::max (0.05, main->second.last - main->second.first);
        const bool isWheel = values.size() > 40 && (double) values.size() / seconds > 60;
        r.kind = isWheel ? Learned::Kind::wheel : Learned::Kind::encoder;

        if (isWheel)
            for (auto& [address, h] : heard)
                if (address.isNote() && h.first <= main->second.first + 0.05) r.touch = address;
        return r;
    }

    r.isCertain = true;
    return r;
}

Result<std::string> controlFor (const Learned& l, const Action& a, const std::string& deck)
{
    using Kind = Learned::Kind;
    const auto name = "\"" + textOf (a) + "\"";

    if (l.kind == Kind::button && ! suits (a, Suits::buttons))
        return Error { name + " needs a knob or a fader, and this is a button." };
    if (l.kind == Kind::knob && ! suits (a, Suits::knobs))
        return Error { name + (suits (a, Suits::buttons) ? " needs a button" : " needs a knob without ends") + ", and this one has ends." };
    if ((l.kind == Kind::encoder || l.kind == Kind::wheel) && ! suits (a, Suits::encoders))
        return Error { name + (suits (a, Suits::buttons) ? " needs a button" : " can't be turned") + ", and this is a knob without ends." };

    nlohmann::ordered_json entry;
    entry["midi"] = textOf (l.at);
    if (l.low) entry["low"] = textOf (*l.low);
    entry["do"] = textOf (a);
    if (! deck.empty()) entry["deck"] = deck;

    if (l.kind == Kind::encoder || l.kind == Kind::wheel) entry["as"] = nameOf (l.encoding);
    else if (l.kind == Kind::button && ! l.at.isNote()) entry["as"] = "button";
    if (l.isInverted) entry["invert"] = true;
    if (l.kind == Kind::button) entry["lamp"] = true;

    // The same reader as for files, so that nothing can be learned that can't be loaded.
    nlohmann::ordered_json whole { { "name", "learned" }, { "controls", { entry } } };
    if (a.does == Does::mode) whole["modes"] = { a.mode };
    if (auto check = readMapping (whole.dump()); ! check) return check.error();
    return entry.dump();
}

Action likelyAction (const Learned& l)
{
    Action a;
    switch (l.kind)
    {
        case Learned::Kind::button:     a.does = Does::button; break;
        case Learned::Kind::encoder:    a.does = Does::browse; a.argument = 1; break;
        case Learned::Kind::wheel:      a.does = Does::wheel; break;
        case Learned::Kind::knob:
            a.does = Does::value;
            a.param = engine::deckParam (0, engine::DeckParam::fader);
            break;
    }
    return a;
}
}
