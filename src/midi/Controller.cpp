#include "Controller.h"
#include "Taper.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace spritz::midi
{
using booth::Button;

Controller::Controller (std::shared_ptr<const Mapping> mapping, Desk& d, std::array<int, 2> firstDecks)
    : map (std::move (mapping)), desk (d), outbox (map->messagesPerSecond), parts (map->controls.size()), sides (firstDecks)
{
    for (std::size_t i = 0; i < map->controls.size(); ++i)
    {
        auto& c = map->controls[i];
        if (c.at)           routes[*c.at].push_back ({ i, Half::whole, false });
        if (c.low)          routes[*c.low].push_back ({ i, Half::low, false });
        if (c.shifted)      routes[*c.shifted].push_back ({ i, Half::whole, true });
        if (c.shiftedLow)   routes[*c.shiftedLow].push_back ({ i, Half::low, true });

        const auto takeover = c.takeover.value_or (map->takeover);
        parts[i].pickup = parts[i].shiftPickup = Pickup (takeover);
    }

    for (std::size_t i = 0; i < effects.size(); ++i)
        if (i > 0) effects[i].decks[i - 1] = true;
        else effects[0].decks = decksOfEffects();

    for (auto& b : map->start) outbox.send (b);
}

Controller::~Controller()
{
    releaseAll();
}

//==============================================================================
int Controller::deckOf (const Place& p) const
{
    return p.kind == Place::Kind::none ? -1 : p.kind == Place::Kind::fixed ? p.index : sides[(std::size_t) p.index];
}

int Controller::modeOf (const Control& c) const
{
    return modes[(std::size_t) std::max (0, deckOf (c.place))];
}

bool Controller::isActive (const Control& c) const
{
    return c.mode < 0 || c.mode == modeOf (c);
}

const Action& Controller::actionOf (const Control& c, bool isShifted) const
{
    return (isShifted || shiftsDown > 0) && c.shiftAction.does != Does::nothing ? c.shiftAction : c.action;
}

bool Controller::isBusy() const
{
    return std::any_of (wheels.begin(), wheels.end(), [] (auto& w) { return w.isBusy(); })
        || std::any_of (parts.begin(), parts.end(), [] (auto& p) { return p.halves.isWaiting(); });
}

//==============================================================================
void Controller::receive (const Message& m, double now)
{
    const auto found = routes.find (m.at);
    if (found == routes.end() || isFinished) return;

    // One control has several entries if the pads have modes. The entry for the present mode comes before one for all.
    const Route* best = nullptr;
    for (auto& r : found->second)
    {
        auto& c = map->controls[r.control];
        auto& part = parts[r.control];

        // A release goes to what was pressed, whatever SHIFT, the mode and the deck are by now.
        if (c.reading == Reading::button && part.held.isDown && m.value == 0)
        {
            letGo (r.control, now);
            forgetLamp (c);
            return;
        }

        if (isActive (c) && (best == nullptr || c.mode >= 0)) best = &r;
    }

    if (best == nullptr) return;
    auto& c = map->controls[best->control];
    auto& part = parts[best->control];

    switch (c.reading)
    {
        case Reading::button:
            if (m.value > 0) press (best->control, best->isShifted, now);
            else if (c.action.does == Does::wheelTouch || c.action.does == Does::effectWhile) end (c.action, deckOf (c.place), now);
            break;

        case Reading::steps:
            if (const int steps = stepsOf (m.value, c.encoding); steps != 0)
                turn (best->control, c.isInverted ? -steps : steps, best->isShifted, now);
            break;

        case Reading::position:
            if (m.at.isPitchBend())
                move (best->control, m.value, 16383, best->isShifted, now);
            else if (! c.low)
                move (best->control, m.value, 127, best->isShifted, now);
            else
            {
                part.isShifted = best->isShifted;
                const auto whole = best->half == Half::low ? part.halves.low (m.value, now) : part.halves.high (m.value, now);
                if (whole) move (best->control, *whole, 16383, best->isShifted, now);
            }
            break;
    }
}

void Controller::tick (double now)
{
    if (isFinished) return;

    for (std::size_t i = 0; i < parts.size(); ++i)
        if (const auto whole = parts[i].halves.tick (now))
            move (i, *whole, 16383, parts[i].isShifted, now);

    for (auto& w : wheels) w.tick (desk, now);

    if (map->keepAliveSeconds > 0 && now - keptAliveAt >= map->keepAliveSeconds)
    {
        outbox.send (map->keepAlive);
        keptAliveAt = now;
    }

    if (now - shownAt >= 0.01)
    {
        showLamps (now);
        shownAt = now;
    }
}

//==============================================================================
void Controller::press (std::size_t i, bool isShifted, double now)
{
    auto& c = map->controls[i];
    auto& held = parts[i].held;

    // The release got lost.
    if (held.isDown) letGo (i, now);

    held = { true, actionOf (c, isShifted), deckOf (c.place) };
    begin (c, held.action, held.deck, now);
}

void Controller::letGo (std::size_t i, double now)
{
    auto& held = parts[i].held;
    held.isDown = false;
    end (held.action, held.deck, now);
}

void Controller::begin (const Control& c, const Action& a, int deck, double now)
{
    auto param = a.param;
    if (! param.isMaster()) param.scope = (std::uint8_t) std::max (0, deck);

    switch (a.does)
    {
        case Does::button:          desk.press (deck, a.button, a.argument); break;
        case Does::toggle:
        {
            const auto usual = engine::infoFor (param).defaultValue;
            if (std::abs (desk.value (param) - usual) > 0.01f) desk.set (param, usual), desk.letGo (param);
            else desk.set (param, c.amount.value_or (engine::infoFor (param).max));
            break;
        }
        case Does::hold:            desk.set (param, c.amount.value_or (engine::infoFor (param).max)); break;
        case Does::reset:           desk.set (param, engine::infoFor (param).defaultValue); break;
        case Does::tempoRange:      desk.nextTempoRange (deck); break;

        case Does::wheelTouch:      wheelOf (deck).touch (desk, deck, true, vinyl[(std::size_t) deck] && shiftsDown == 0, now); break;
        case Does::vinyl:           for (int d = 0; d < 4; ++d) if (deck < 0 || d == deck) vinyl[(std::size_t) d] = ! vinyl[(std::size_t) d];
                                    break;
        case Does::shift:           ++shiftsDown; break;
        case Does::mode:            setMode (deck, a.mode); break;
        case Does::deck:            setSide (a.argument % 2, a.argument); break;
        case Does::otherDeck:       setSide (c.place.index, sides[(std::size_t) c.place.index] ^ 2); break;

        case Does::toStart:         desk.seek (deck, 0); break;
        case Does::load:            desk.load (deck); break;
        case Does::eject:           desk.eject (deck); break;
        case Does::giveBack:        desk.giveBack (deck); break;
        case Does::browse:          desk.browse (a.argument); break;
        case Does::browseLists:     desk.browseLists (a.argument); break;
        case Does::open:            desk.open(); break;
        case Does::sample:          desk.sample (a.argument, true); break;

        case Does::effect:          changeEffects (deck, [&] (Effects& e) { e.which = (engine::Fx) a.argument; }); break;
        case Does::nextEffect:      changeEffects (deck, [] (Effects& e) { e.which = (engine::Fx) (((int) e.which + 1) % engine::numFx); }); break;
        case Does::previousEffect:  changeEffects (deck, [] (Effects& e) { e.which = (engine::Fx) (((int) e.which + engine::numFx - 1) % engine::numFx); }); break;
        case Does::effectOn:
        {
            // Somebody else may have switched it off in the meantime.
            const bool wasHeard = isHeard (effectsOf (deck));
            effectsOf (deck).isOn = wasHeard;
            changeEffect (deck, [&] (Effects& e) { e.isOn = ! wasHeard; });
            break;
        }
        case Does::effectHold:      changeEffect (deck, [] (Effects& e) { e.isOn = true; }); break;
        case Does::effectDeck:      changeEffect (deck, [&] (Effects& e) { e.decks[(std::size_t) a.argument] = ! e.decks[(std::size_t) a.argument]; }); break;
        case Does::effectOnly:      changeEffect (deck, [&] (Effects& e) { e.decks.fill (false); e.decks[(std::size_t) a.argument] = true; }); break;
        case Does::effectWhile:     changeEffect (deck, [&] (Effects& e) { e.decks[(std::size_t) a.argument] = true; }); break;
        case Does::effectAll:       changeEffect (deck, [] (Effects& e) { e.decks.fill (true); }); break;
        case Does::shorter:         changeLength (deck, 0.5f); break;
        case Does::longer:          changeLength (deck, 2.0f); break;
        default:                    break;
    }
}

void Controller::end (const Action& a, int deck, double now)
{
    switch (a.does)
    {
        case Does::button:          desk.release (deck, a.button, a.argument); break;
        case Does::sample:          desk.sample (a.argument, false); break;
        case Does::shift:           shiftsDown = std::max (0, shiftsDown - 1); break;
        case Does::wheelTouch:      wheelOf (deck).touch (desk, deck, false, false, now); break;
        case Does::effectHold:      changeEffect (deck, [] (Effects& e) { e.isOn = false; }); break;
        case Does::effectWhile:     changeEffect (deck, [&] (Effects& e) { e.decks[(std::size_t) a.argument] = false; }); break;
        case Does::hold:
        {
            auto param = a.param;
            if (! param.isMaster()) param.scope = (std::uint8_t) deck;
            desk.set (param, engine::infoFor (param).defaultValue);
            desk.letGo (param);
            break;
        }
        default:                    break;
    }
}

//==============================================================================
void Controller::move (std::size_t i, int value, int most, bool isShifted, double now)
{
    auto& c = map->controls[i];
    auto& part = parts[i];
    const auto& action = actionOf (c, isShifted);
    const auto deck = deckOf (c.place);
    const bool isShiftAction = &action == &c.shiftAction;

    auto param = action.param;
    if (! param.isMaster()) param.scope = 0;
    const bool withMiddle = action.does == Does::filter || action.does == Does::tempo || (action.does == Does::value && hasMiddle (param));
    auto hand = positionOf (value, most, withMiddle);
    if (c.isInverted) hand = 1 - hand;

    // The same knob with SHIFT is another one, which was left somewhere else.
    auto& pickup = isShiftAction ? part.shiftPickup : part.pickup;
    if (c.shiftAction.does != Does::nothing) (isShiftAction ? part.pickup : part.shiftPickup).forget();

    const auto answer = pickup.move (now, hand, valueOf (action, deck), most > 127 ? 4.0f / 16383 : 1.0f / 127);
    if (answer.moves)           setValue (action, deck, answer.position);
    else if (answer.isTouched)  hold (action, deck);
}

float Controller::valueOf (const Action& a, int deck) const
{
    if (a.does == Does::filter)         return desk.filter (deck) / 2 + 0.5f;
    if (a.does == Does::tempo)          return desk.tempo (deck);
    if (a.does == Does::effectAmount)   return effectsOf (deck).amount;

    auto param = a.param;
    if (! param.isMaster()) param.scope = (std::uint8_t) deck;
    return toPosition (param, desk.value (param));
}

void Controller::setValue (const Action& a, int deck, float position)
{
    if (a.does == Does::filter)         desk.setFilter (deck, position * 2 - 1);
    else if (a.does == Does::tempo)     desk.setTempo (deck, position);
    else if (a.does == Does::effectAmount)
        changeEffects (deck, [&] (Effects& e) { e.amount = position; });
    else
    {
        auto param = a.param;
        if (! param.isMaster()) param.scope = (std::uint8_t) deck;
        desk.set (param, toValue (param, position));
    }
}

void Controller::hold (const Action& a, int deck)
{
    using engine::DeckParam;
    if (a.does == Does::filter)
    {
        desk.hold (engine::deckParam (deck, DeckParam::highPass));
        desk.hold (engine::deckParam (deck, DeckParam::lowPass));
    }
    else if (a.does == Does::value)
    {
        auto param = a.param;
        if (! param.isMaster()) param.scope = (std::uint8_t) deck;
        desk.hold (param);
    }
}

std::vector<Controller::Ghost> Controller::ghosts() const
{
    std::vector<Ghost> result;
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        auto& c = map->controls[i];
        const auto deck = deckOf (c.place);
        for (const bool isShift : { false, true })
        {
            auto& pickup = isShift ? parts[i].shiftPickup : parts[i].pickup;
            const auto& action = isShift ? c.shiftAction : c.action;
            if (pickup.isWaiting()) result.push_back ({ action, deck, pickup.handAt(), valueOf (action, deck) });
        }
    }
    return result;
}

//==============================================================================
void Controller::turn (std::size_t i, int steps, bool isShifted, double now)
{
    auto& c = map->controls[i];
    const auto& action = actionOf (c, isShifted);
    const auto deck = deckOf (c.place);
    step (c, action, deck, steps, now);
}

void Controller::step (const Control& c, const Action& a, int deck, int steps, double now)
{
    const auto turns = (double) steps / (c.ticksPerTurn > 0 ? c.ticksPerTurn : map->ticksPerTurn);

    switch (a.does)
    {
        case Does::wheel:       wheelOf (deck).turn (desk, deck, turns, shiftsDown > 0, now); return;
        case Does::wheelSearch: wheelOf (deck).turn (desk, deck, turns, true, now); return;
        case Does::wheelRim:
            // Pushing the rim of a record that is held turns it as well.
            wheelOf (deck).turn (desk, deck, turns, shiftsDown > 0, now);
            return;

        case Does::browse:      desk.browse (steps * a.argument); return;
        case Does::browseLists: desk.browseLists (steps * a.argument); return;

        case Does::value:
        case Does::filter:
        case Does::tempo:
        case Does::effectAmount:
            setValue (a, deck, std::clamp (valueOf (a, deck) + (float) steps * c.amount.value_or (1.0f / 100), 0.0f, 1.0f));
            return;

        default: break;
    }

    auto each = a;
    if (steps < 0)
    {
        if (a.does == Does::nextEffect)     each.does = Does::previousEffect;
        else if (a.does == Does::longer)    each.does = Does::shorter;
        else switch (a.button)
        {
            case Button::loopDouble:        each.button = Button::loopHalve; break;
            case Button::jumpForward:       each.button = Button::jumpBack; break;
            case Button::moveLoopForward:   each.button = Button::moveLoopBack; break;
            case Button::nudgeForward:      each.button = Button::nudgeBack; break;
            case Button::keyUp:             each.button = Button::keyDown; break;
            default:                        return;
        }
    }

    // A knob that was spun hard would otherwise end up at a loop of nothing.
    for (int n = std::min (std::abs (steps), 4); --n >= 0;)
    {
        begin (c, each, deck, now);
        end (each, deck, now);
    }
}

//==============================================================================
void Controller::setSide (int side, int deck)
{
    auto& current = sides[(std::size_t) side];
    if (current == deck) return;

    wheelOf (current).end (desk);
    current = deck;

    for (std::size_t i = 0; i < parts.size(); ++i)
        if (map->controls[i].place == Place { Place::Kind::side, side })
        {
            parts[i].pickup.forget();
            parts[i].shiftPickup.forget();
            forgetLamp (map->controls[i]);
        }
}

void Controller::setMode (int deck, const std::string& name)
{
    const auto found = std::find (map->modes.begin(), map->modes.end(), name);
    if (found == map->modes.end()) return;

    for (int d = 0; d < 4; ++d)
        if (deck < 0 || d == deck) modes[(std::size_t) d] = (int) (found - map->modes.begin());
}

void Controller::releaseAll()
{
    for (std::size_t i = 0; i < parts.size(); ++i)
        if (parts[i].held.isDown) letGo (i, 0);

    for (auto& w : wheels) w.end (desk);
    shiftsDown = 0;
}

void Controller::finish()
{
    if (isFinished) return;
    releaseAll();
    outbox.darken (map->dark);
    isFinished = true;
}

std::vector<Bytes> Controller::output (double now)
{
    auto result = outbox.take (now);

    // After the lamps, because some devices don't listen anymore once they have been told that this is the end.
    if (isFinished && ! hasStopped && outbox.isEmpty())
    {
        result.insert (result.end(), map->stop.begin(), map->stop.end());
        hasStopped = true;
    }
    return result;
}

void Controller::refresh()
{
    outbox.forgetAll();
    for (auto& p : parts)
    {
        p.pickup.forget();
        p.shiftPickup.forget();
    }
    for (auto& b : map->start) outbox.send (b);
}
}
