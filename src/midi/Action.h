#pragma once

#include "base/Result.h"
#include "booth/Booth.h"
#include <string>
#include <string_view>
#include <vector>

/** What a control does, in the words of mappings: "play", "hotCue 3", "loop 1/2", "low", "echo.time". */
namespace spritz::midi
{
enum class Does : unsigned char
{
    nothing,
    button,                                     // of the booth
    value,                                      // a parameter: a knob moves it, "toggle" and "hold" are for buttons
    toggle, hold, reset,
    filter, tempo, tempoRange,
    wheel, wheelRim, wheelSearch, wheelTouch, vinyl,
    shift, mode, deck, otherDeck,
    toStart, load, eject, giveBack,
    browse, browseLists, open,
    sample,
    effect, nextEffect, previousEffect,         // which one the controls below are for
    effectOn, effectHold, effectAmount,         // hold: as long as it is held
    effectDeck, effectOnly, effectWhile, effectAll, // on which decks: switched, no other, as long as it is held, all
    shorter, longer,
    level, masterLevel, progress, loaded, taken // only for lamps
};

struct Action
{
    Does does = Does::nothing;
    booth::Button button = booth::Button::play;
    int argument = 0;                           // as the booth and the desk take it
    engine::ParamId param {};                   // the deck in it is filled in later, unless it is the master's
    std::string mode;

    bool operator== (const Action&) const = default;
};

/** What a control has to be like for an action. */
enum class Suits : unsigned char { buttons, knobs, encoders, wheels, lamps };

Result<Action> readAction (std::string_view);
std::string textOf (const Action&);

bool suits (const Action&, Suits);
/** Every action, as a mapping would write it, for lists to choose from. Arguments stand for what is possible: "hotCue 1". */
std::vector<std::string> allActions();
}
