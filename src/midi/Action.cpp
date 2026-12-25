#include "Action.h"
#include "Desk.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <optional>
#include <utility>

namespace spritz::midi
{
namespace
{
using booth::Button;

enum class Takes : unsigned char { nothing, slot, size, beats, stem, deck, mode, effect, steps, param };

struct Word
{
    std::string_view name;
    Does does;
    Takes takes = Takes::nothing;
    Button button = Button::play;
    int argument = 0;                           // of what takes nothing
};

constexpr Word press (std::string_view name, Button b, Takes takes = Takes::nothing, int argument = 0)
{
    return { name, Does::button, takes, b, argument };
}

constexpr std::array words
{
    press ("play", Button::play), press ("cue", Button::cue), press ("sync", Button::sync),
    press ("syncOnce", Button::sync, Takes::nothing, 1), press ("syncTempo", Button::sync, Takes::nothing, 2), press ("keyLock", Button::keyLock),
    press ("slip", Button::slip), press ("quantize", Button::quantize),
    press ("hotCue", Button::hotCue, Takes::slot), press ("clearHotCue", Button::clearHotCue, Takes::slot),
    press ("loop", Button::loop, Takes::size), press ("loopHalve", Button::loopHalve), press ("loopDouble", Button::loopDouble),
    press ("loopIn", Button::loopIn), press ("loopOut", Button::loopOut), press ("reloop", Button::reloop),
    press ("roll", Button::roll, Takes::size),
    press ("jumpBack", Button::jumpBack, Takes::beats), press ("jumpForward", Button::jumpForward, Takes::beats),
    press ("moveLoopBack", Button::moveLoopBack, Takes::beats), press ("moveLoopForward", Button::moveLoopForward, Takes::beats),
    press ("nudgeBack", Button::nudgeBack), press ("nudgeForward", Button::nudgeForward),
    press ("bendDown", Button::bendDown), press ("bendUp", Button::bendUp),
    press ("keyDown", Button::keyDown), press ("keyUp", Button::keyUp), press ("keySync", Button::keySync), press ("keyReset", Button::keyReset),
    press ("headphones", Button::headphones), press ("headphonesOnly", Button::headphones, Takes::nothing, 1),
    press ("muteStem", Button::muteStem, Takes::stem), press ("soloStem", Button::soloStem, Takes::stem),
    press ("killLow", Button::killLow), press ("killMid", Button::killMid), press ("killHigh", Button::killHigh),
    press ("reverse", Button::reverse), press ("reverseOn", Button::reverse, Takes::nothing, 1), press ("brake", Button::brake), press ("spinback", Button::spinback),

    Word { "toggle", Does::toggle, Takes::param }, Word { "hold", Does::hold, Takes::param }, Word { "reset", Does::reset, Takes::param },
    Word { "filter", Does::filter }, Word { "tempo", Does::tempo }, Word { "tempoRange", Does::tempoRange },
    Word { "wheel", Does::wheel }, Word { "wheelRim", Does::wheelRim }, Word { "wheelSearch", Does::wheelSearch },
    Word { "wheelTouch", Does::wheelTouch }, Word { "vinyl", Does::vinyl },
    Word { "shift", Does::shift }, Word { "mode", Does::mode, Takes::mode },
    Word { "deck", Does::deck, Takes::deck }, Word { "otherDeck", Does::otherDeck },
    Word { "toStart", Does::toStart }, Word { "load", Does::load }, Word { "eject", Does::eject }, Word { "giveBack", Does::giveBack },
    Word { "browse", Does::browse, Takes::steps }, Word { "browseLists", Does::browseLists, Takes::steps }, Word { "open", Does::open },
    Word { "sample", Does::sample, Takes::slot },
    Word { "effect", Does::effect, Takes::effect }, Word { "nextEffect", Does::nextEffect }, Word { "previousEffect", Does::previousEffect },
    Word { "effectOn", Does::effectOn }, Word { "effectHold", Does::effectHold }, Word { "effectAmount", Does::effectAmount }, Word { "effectDeck", Does::effectDeck, Takes::deck },
    Word { "effectOnly", Does::effectOnly, Takes::deck }, Word { "effectWhile", Does::effectWhile, Takes::deck }, Word { "effectAll", Does::effectAll },
    Word { "effectShorter", Does::shorter }, Word { "effectLonger", Does::longer },
    Word { "level", Does::level }, Word { "masterLevel", Does::masterLevel }, Word { "progress", Does::progress },
    Word { "loaded", Does::loaded }, Word { "taken", Does::taken }
};

const Word* find (std::string_view name)
{
    const auto w = std::find_if (words.begin(), words.end(), [&] (const Word& x) { return x.name == name; });
    return w == words.end() ? nullptr : &*w;
}

const Word* find (const Action& a)
{
    const auto w = std::find_if (words.begin(), words.end(), [&] (const Word& x)
                                 { return x.does == a.does && (a.does != Does::button || (x.button == a.button && (x.takes != Takes::nothing || x.argument == a.argument))); });
    return w == words.end() ? nullptr : &*w;
}

std::optional<engine::ParamId> findParam (std::string_view name)
{
    if (const auto p = engine::findDeckParam (0, name)) return p;

    const auto all = engine::masterParameters();
    for (std::size_t i = 0; i < all.size(); ++i)
        if (all[i].id == name)
            return engine::ParamId { engine::ParamId::masterScope, (std::uint8_t) i };

    return {};
}

std::optional<int> number (std::string_view text)
{
    int value = 0;
    const auto read = std::from_chars (text.data(), text.data() + text.size(), value);
    if (read.ec != std::errc() || read.ptr != text.data() + text.size()) return {};
    return value;
}

std::optional<int> powerOf (std::string_view text)
{
    const bool isPart = text.starts_with ("1/");
    const auto n = number (isPart ? text.substr (2) : text);
    if (! n || *n < 1 || *n > 512) return {};

    int power = 0;
    while ((1 << power) < *n) ++power;
    if ((1 << power) != *n) return {};
    return isPart ? -power : power;
}

std::string sizeText (int power)            { return power >= 0 ? std::to_string (1 << power) : "1/" + std::to_string (1 << -power); }

/** How many letters have to change to turn one word into the other. */
int distance (std::string_view a, std::string_view b)
{
    std::vector<int> row (b.size() + 1);
    for (std::size_t i = 0; i < row.size(); ++i) row[i] = (int) i;

    for (std::size_t i = 1; i <= a.size(); ++i)
    {
        int diagonal = std::exchange (row[0], (int) i);
        for (std::size_t j = 1; j <= b.size(); ++j)
        {
            const int replaced = diagonal + (a[i - 1] != b[j - 1]);
            diagonal = row[j];
            row[j] = std::min ({ replaced, row[j] + 1, row[j - 1] + 1 });
        }
    }
    return row.back();
}

Error unknown (std::string_view name)
{
    std::string_view nearest;
    int best = 4;
    const auto consider = [&] (std::string_view other)
    {
        if (const int d = distance (name, other); d < best) best = d, nearest = other;
    };

    for (auto& w : words) consider (w.name);
    for (auto& p : engine::deckParameters()) consider (p.id);
    for (auto& p : engine::masterParameters()) consider (p.id);

    auto text = "there is no action \"" + std::string (name) + "\"";
    return Error { nearest.empty() ? text + ". docs/controllers.md lists them all." : text + ". Did you mean \"" + std::string (nearest) + "\"?" };
}
}

Result<Action> readAction (std::string_view text)
{
    const auto space = text.find (' ');
    const auto name = text.substr (0, space), rest = space == text.npos ? std::string_view {} : text.substr (space + 1);

    Action a;
    const auto wrong = [&] (std::string_view expected) { return Error { "\"" + std::string (text) + "\" needs " + std::string (expected) + "." }; };

    const auto* word = find (name);
    if (word == nullptr)
    {
        const auto p = rest.empty() ? findParam (name) : std::nullopt;
        if (! p) return unknown (name);
        a.does = Does::value;
        a.param = *p;
        return a;
    }

    a.does = word->does;
    a.button = word->button;
    a.argument = word->argument;

    switch (word->takes)
    {
        case Takes::nothing:
            if (! rest.empty()) return Error { "\"" + std::string (name) + "\" takes nothing after it, but says \"" + std::string (rest) + "\"." };
            break;

        case Takes::slot:
        case Takes::deck:
        {
            const auto n = number (rest);
            const int most = word->takes == Takes::deck ? 4 : a.does == Does::sample ? engine::numSampleSlots : numHotCues;
            if (! n || *n < 1 || *n > most) return wrong ("a number from 1 to " + std::to_string (most));
            a.argument = *n - 1;
            break;
        }

        case Takes::size:
        {
            const auto power = powerOf (rest);
            if (! rest.empty() && ! power) return wrong ("a size in beats, such as 1/4, 1 or 16, or nothing for the size that is set");
            a.argument = ! power ? 0 : *power == 0 ? booth::oneBeat : *power;
            break;
        }

        case Takes::beats:
        {
            const auto n = number (rest);
            if (! n || *n < 1 || *n > 512) return wrong ("a number of beats from 1 to 512");
            a.argument = *n;
            break;
        }

        case Takes::steps:
        {
            const auto n = rest.empty() ? 1 : number (rest);
            if (! n || *n == 0) return wrong ("a number of rows, less than 0 for upward, or nothing");
            a.argument = *n;
            break;
        }

        case Takes::stem:
        {
            const auto stem = std::find (stemNames.begin(), stemNames.end(), rest);
            if (stem == stemNames.end()) return wrong ("a stem: drums, bass, melody or vocals");
            a.argument = (int) (stem - stemNames.begin());
            break;
        }

        case Takes::effect:
        {
            for (int f = 0; f < engine::numFx; ++f)
                if (engine::nameOf ((engine::Fx) f) == rest)
                {
                    a.argument = f;
                    return a;
                }
            return wrong ("an effect: echo, reverb, flanger, phaser, gate, crush, roll or noise");
        }

        case Takes::mode:
            if (rest.empty()) return wrong ("the name of one of the mapping's modes");
            a.mode = rest;
            break;

        case Takes::param:
        {
            const auto p = findParam (rest);
            if (! p) return wrong ("a parameter, such as low, echo or crossfader");
            a.param = *p;
            break;
        }
    }

    return a;
}

std::string textOf (const Action& a)
{
    if (a.does == Does::value) return std::string (engine::infoFor (a.param).id);

    const auto* word = find (a);
    if (word == nullptr) return "nothing";
    const auto name = std::string (word->name);

    switch (word->takes)
    {
        case Takes::nothing:    return name;
        case Takes::slot:
        case Takes::deck:       return name + " " + std::to_string (a.argument + 1);
        case Takes::size:       return a.argument == 0 ? name : name + " " + sizeText (a.argument == booth::oneBeat ? 0 : a.argument);
        case Takes::beats:      return name + " " + std::to_string (a.argument);
        case Takes::steps:      return a.argument == 1 ? name : name + " " + std::to_string (a.argument);
        case Takes::stem:       return name + " " + std::string (stemNames[(std::size_t) a.argument]);
        case Takes::effect:     return name + " " + std::string (engine::nameOf ((engine::Fx) a.argument));
        case Takes::mode:       return name + " " + a.mode;
        case Takes::param:      return name + " " + std::string (engine::infoFor (a.param).id);
    }
    return name;
}

bool suits (const Action& a, Suits s)
{
    switch (a.does)
    {
        case Does::nothing:         return false;
        case Does::value:
        case Does::filter:
        case Does::tempo:
        case Does::effectAmount:    return s == Suits::knobs || s == Suits::encoders;

        case Does::wheel:
        case Does::wheelRim:
        case Does::wheelSearch:     return s == Suits::wheels || s == Suits::encoders;

        case Does::browse:
        case Does::browseLists:     return s == Suits::encoders || s == Suits::buttons;

        case Does::level:
        case Does::masterLevel:
        case Does::progress:
        case Does::loaded:
        case Does::taken:           return s == Suits::lamps;

        // Those that have an opposite can be turned.
        case Does::nextEffect:
        case Does::longer:          return s == Suits::buttons || s == Suits::encoders;
        case Does::button:
        {
            const bool hasOpposite = a.button == Button::loopDouble || a.button == Button::jumpForward || a.button == Button::moveLoopForward
                                  || a.button == Button::nudgeForward || a.button == Button::keyUp;
            return s == Suits::buttons || (s == Suits::encoders && hasOpposite);
        }

        default:                    return s == Suits::buttons;
    }
}

std::vector<std::string> allActions()
{
    std::vector<std::string> result;

    for (auto& w : words)
    {
        const auto example = w.takes == Takes::slot || w.takes == Takes::deck ? " 1"
                           : w.takes == Takes::beats || w.takes == Takes::size ? " 4"
                           : w.takes == Takes::stem ? " vocals"
                           : w.takes == Takes::mode ? " name"
                           : w.takes == Takes::effect || w.takes == Takes::param ? " echo" : "";
        result.push_back (std::string (w.name) + example);
    }

    for (auto& p : engine::deckParameters()) if (find (p.id) == nullptr) result.emplace_back (p.id);
    for (auto& p : engine::masterParameters()) result.emplace_back (p.id);
    return result;
}
}
