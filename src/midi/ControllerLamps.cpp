#include "Controller.h"
#include "Taper.h"
#include <algorithm>
#include <cmath>
#include <set>

/** The half of a Controller that goes to the device. Lamps show what is, not what was pressed, so they are right
    whoever pressed it. */
namespace spritz::midi
{
namespace
{
using booth::Button;
using Shine = booth::DeckStatus::Lamp;

Shine when (bool isOn)                      { return isOn ? Shine::on : Shine::off; }

/** All lamps blink together. */
bool isLit (Shine s, double now)
{
    const auto phase = [now] (double hertz) { return now * hertz - std::floor (now * hertz) < 0.5; };
    return s == Shine::on || (s == Shine::slow && phase (1)) || (s == Shine::fast && phase (2));
}

struct Lab { double l, a, b; };

/** Oklab, by Björn Ottosson, where distances are about as large as they look. */
Lab toLab (std::uint32_t color)
{
    const auto part = [color] (int shift) { return std::pow ((color >> shift & 0xff) / 255.0, 2.2); };
    const auto r = part (16), g = part (8), b = part (0);
    const auto l = std::cbrt (0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const auto m = std::cbrt (0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const auto s = std::cbrt (0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    return { 0.2104542553 * l + 0.7936177850 * m - 0.0040720468 * s, 1.9779984951 * l - 2.4285922050 * m + 0.4505937099 * s,
             0.0259040371 * l + 0.7827717662 * m - 0.8086757660 * s };
}
}

int Controller::colorOf (std::uint32_t color) const
{
    const auto want = toLab (color);
    double best = 1e9;
    int result = 0;

    for (auto& [other, value] : map->colors)
    {
        const auto have = toLab (other);
        // The hue matters more than how bright it is: a dark red pad is a red pad.
        const auto distance = 0.3 * std::pow (want.l - have.l, 2) + std::pow (want.a - have.a, 2) + std::pow (want.b - have.b, 2);
        if (distance < best) best = distance, result = value;
    }
    return result;
}

int Controller::valueOf (const Lamp& lamp, int deck, double now) const
{
    const auto& a = lamp.shows;
    const auto& view = views[(std::size_t) std::max (0, deck)];
    const auto light = [&] (Shine s) { return isLit (s, now) ? lamp.on : lamp.off; };
    const auto part = [&] (double x) { return lamp.from + (int) std::lround (std::clamp (x, 0.0, 1.0) * (lamp.to - lamp.from)); };

    auto param = a.param;
    if (! param.isMaster()) param.scope = (std::uint8_t) std::max (0, deck);

    switch (a.does)
    {
        case Does::button: break;

        case Does::value:           return part (toPosition (param, desk.value (param)));
        case Does::filter:          return part (desk.filter (deck) / 2 + 0.5);
        case Does::tempo:           return part (desk.tempo (deck));
        case Does::level:           return part (view.level);
        case Does::masterLevel:     return part (desk.masterLevel());
        case Does::progress:        return part (view.length > 0 ? view.seconds / view.length : 0);
        case Does::toggle:
        case Does::hold:            return light (when (std::abs (desk.value (param) - engine::infoFor (param).defaultValue) > 0.01f));

        case Does::loaded:
        case Does::load:
        case Does::eject:           return light (when (view.isLoaded));
        case Does::taken:
        case Does::giveBack:        return light (when (view.isTaken));
        case Does::shift:           return light (when (shiftsDown > 0));
        case Does::vinyl:           return light (when (vinyl[(std::size_t) std::max (0, deck)]));
        case Does::mode:            return light (when (map->modes[(std::size_t) modes[(std::size_t) std::max (0, deck)]] == a.mode));
        case Does::deck:            return light (when (sides[(std::size_t) (a.argument % 2)] == a.argument));
        case Does::otherDeck:       return light (when (deck >= 2));
        case Does::sample:          return light (when (desk.samplePlays (a.argument)));
        case Does::effectHold:
        case Does::effectOn:        return light (when (isHeard (effectsOf (deck))));
        case Does::effectAmount:    return part (effectsOf (deck).amount);
        case Does::effect:          return light (when ((int) effectsOf (deck).which == a.argument));
        case Does::effectOnly:
        case Does::effectWhile:
        case Does::effectDeck:      return light (when (effectsOf (deck).decks[(std::size_t) a.argument]));
        default:                    return lamp.off;
    }

    using engine::DeckParam;
    const auto isDown = [&] (engine::ParamId p) { return desk.value (p) < 0.01f; };
    const auto isPressed = [&]
    {
        return std::any_of (parts.begin(), parts.end(), [&] (auto& p) { return p.held.isDown && p.held.deck == deck && p.held.action == a; });
    };

    switch (a.button)
    {
        case Button::play:          return light (view.play);
        case Button::cue:           return light (view.cue);
        case Button::sync:          return light (when (view.sync));
        case Button::keyLock:       return light (when (view.keyLock));
        case Button::slip:          return light (when (view.slip));
        case Button::quantize:      return light (when (view.quantize));

        case Button::hotCue:
        case Button::clearHotCue:
            if (const auto color = view.hotCues[(std::size_t) a.argument])
                return lamp.isColored ? colorOf (*color) : lamp.on;
            return lamp.off;

        case Button::loop:
        {
            const bool isOn = view.loopBeats > 0 && (a.argument == 0 || std::abs (view.loopBeats - booth::beatsOf (a.argument == booth::oneBeat ? 0 : a.argument)) < 0.001);
            return isOn ? lamp.on : lamp.set.value_or (lamp.off);
        }
        case Button::reloop:
        case Button::loopIn:
        case Button::loopOut:       return light (when (view.loopBeats > 0));

        case Button::headphones:    return light (when (desk.value (engine::deckParam (deck, DeckParam::cue)) > 0.5f));
        case Button::muteStem:      return light (when (! isDown (engine::stemGain (deck, (Stem) a.argument))));
        case Button::soloStem:
        {
            bool isAlone = ! isDown (engine::stemGain (deck, (Stem) a.argument));
            for (int s = 0; s < numStems; ++s) isAlone &= s == a.argument || isDown (engine::stemGain (deck, (Stem) s));
            return light (when (isAlone));
        }
        case Button::killLow:       return light (when (isDown (engine::deckParam (deck, DeckParam::low))));
        case Button::killMid:       return light (when (isDown (engine::deckParam (deck, DeckParam::mid))));
        case Button::killHigh:      return light (when (isDown (engine::deckParam (deck, DeckParam::high))));

        default:                    return isPressed() ? lamp.on : lamp.set.value_or (lamp.off);
    }
}

void Controller::showLamps (double now)
{
    for (int d = 0; d < 4; ++d) views[(std::size_t) d] = desk.deck (d);

    // Two modes of the pads have the same lamps. One that isn't used in this mode is dark.
    std::set<Address> shown;
    for (const bool isSecond : { false, true })
        for (auto& c : map->controls)
        {
            if (! c.lamp) continue;
            if (isActive (c) == isSecond) continue;

            using P = Outbox::Priority;
            const auto does = c.lamp->shows.does;
            const bool isMeter = does == Does::level || does == Does::masterLevel || does == Does::progress;
            const auto value = isSecond ? map->dark : valueOf (*c.lamp, deckOf (c.place), now);

            for (auto& at : c.lamp->at)
                if (shown.insert (at).second)
                    outbox.show (at, value, isMeter ? P::meter : P::button);
        }
}

void Controller::forgetLamp (const Control& c)
{
    // Many devices light their own buttons while they are pressed, and put them out afterward.
    if (c.lamp)
        for (auto& at : c.lamp->at) outbox.forget (at);
}
}
