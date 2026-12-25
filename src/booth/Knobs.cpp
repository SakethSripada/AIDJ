#include "booth/Knobs.h"
#include "booth/Deck.h"
#include <algorithm>
#include <cmath>

namespace spritz::booth
{
using engine::DeckParam;
using engine::MasterParam;
using engine::ParamId;

namespace
{
constexpr float letGoSeconds = 0.5f;


/** The filter knob: nothing happens around its center, and its ends still let something through. */
constexpr float filterCenter = 0.03f, lowPassOff = 20000, lowPassEnd = 40, highPassOff = 20, highPassEnd = 10000;

float hertzAt (float position, float off, float end)
{
    return position <= filterCenter ? off : off * std::pow (end / off, (std::min (position, 1.0f) - filterCenter) / (1 - filterCenter));
}

float positionAt (float hertz, float off, float end)
{
    const float way = std::log (hertz / off) / std::log (end / off);
    return way < 1.0e-4f ? 0.0f : std::min (1.0f, filterCenter + way * (1 - filterCenter));
}
}

bool Knobs::has (Button b)
{
    switch (b)
    {
        case Button::keyDown: case Button::keyUp: case Button::keySync: case Button::keyReset: case Button::headphones:
        case Button::muteStem: case Button::soloStem: case Button::killLow: case Button::killMid: case Button::killHigh:    return true;
        default:                                                                                                            return false;
    }
}

bool Knobs::exists (ParamId p) const
{
    return p.isMaster() ? p.index < engine::numMasterParams : p.scope < desk.decks.size() && p.index < engine::numDeckParams;
}

bool Knobs::refuse (int deck, std::string why)
{
    desk.decks[(std::size_t) deck]->say (std::move (why));
    return false;
}

bool Knobs::mayMove (ParamId p, Hand hand)
{
    if (! exists (p)) return false;
    if (hand == Hand::person || slotOf (p).owner != Hand::person) return true;
    return p.isMaster() ? false : refuse (p.scope, "The human holds " + std::string (engine::infoFor (p).name));
}

void Knobs::send (ParamId p, float value)
{
    if (desk.link.send (engine::SetParam { p, value, 0 })) slotOf (p).sentAt = desk.link.lastSent();
}

void Knobs::release (ParamId p, float glideSeconds)
{
    if (desk.link.send (engine::ReleaseParam { p, glideSeconds })) slotOf (p).sentAt = desk.link.lastSent();
}

float Knobs::value (ParamId p) const
{
    const auto& slot = slotOf (p);
    if (slot.isSilenced) return 0;
    return slot.owner ? slot.value : desk.link.snapshot().value (p);
}

bool Knobs::letsThrough (int deck) const
{
    const float x = value (engine::masterParam (MasterParam::crossfader)), side = value (engine::deckParam (deck, DeckParam::crossfaderSide));
    if (side != 0 && x * side <= -0.98f) return false;
    return value (engine::deckParam (deck, DeckParam::trim)) * value (engine::deckParam (deck, DeckParam::fader)) > inaudible;
}

//==============================================================================
bool Knobs::set (ParamId p, float value, Hand hand)
{
    if (! std::isfinite (value) || ! mayMove (p, hand)) return false;
    auto& slot = slotOf (p);
    const auto& info = engine::infoFor (p);
    slot.owner = hand;
    slot.isLoaded = false;
    slot.value = std::clamp (value, info.min, info.max);

    if (! p.isMaster())
    {
        auto& channel = channels[p.scope];
        if (p.index == (int) DeckParam::lowPass || p.index == (int) DeckParam::highPass) channel.filter.reset();
        if (p.index == (int) DeckParam::semitones) channel.keyIsSynced = false;
    }

    // Under a switch the knob moves without being heard, and counts when the switch is let go of.
    if (! slot.isSilenced) send (p, slot.value);
    return true;
}

void Knobs::letGo (ParamId p, Hand hand)
{
    if (! mayMove (p, hand)) return;

    if (const auto number = switchOf (p))
    {
        auto& channel = channels[p.scope];
        channel.isOff[(std::size_t) *number] = false;
        if (*number < numStems) channel.isSolo[(std::size_t) *number] = false;
        slotOf (p).owner.reset();
        slotOf (p).isLoaded = false;
        applySwitches (p.scope);
        if (slotOf (p).isSilenced) return;              // another stem is soloed
    }

    auto& slot = slotOf (p);
    slot.owner.reset();
    slot.isLoaded = false;
    if (! p.isMaster() && (p.index == (int) DeckParam::lowPass || p.index == (int) DeckParam::highPass)) channels[p.scope].filter.reset();
    release (p, letGoSeconds);
}

void Knobs::letGoOfAll()
{
    for (int deck = 0; deck < (int) desk.decks.size(); ++deck)
    {
        auto& channel = channels[(std::size_t) deck];
        channel.isOff = {};
        channel.isSolo = {};
        channel.switchedBy.reset();
        applySwitches (deck);

        for (int i = 0; i < engine::numDeckParams; ++i)
        {
            const ParamId p { (std::uint8_t) deck, (std::uint8_t) i };
            if (slotOf (p).owner && ! slotOf (p).isLoaded && ! engine::isSetup (p)) letGo (p, Hand::person);
        }
    }

    for (int i = 0; i < engine::numMasterParams; ++i)
        if (const ParamId p { ParamId::masterScope, (std::uint8_t) i }; master[(std::size_t) i].owner && ! engine::isSetup (p)) letGo (p, Hand::person);
}

void Knobs::letGoOfLoaded (int deck)
{
    for (int i = 0; i < engine::numDeckParams; ++i)
        if (const ParamId p { (std::uint8_t) deck, (std::uint8_t) i }; slotOf (p).isLoaded) letGo (p, Hand::person);
}

//==============================================================================
bool Knobs::setFilter (int deck, float position, Hand hand)
{
    const auto low = engine::deckParam (deck, DeckParam::lowPass), high = engine::deckParam (deck, DeckParam::highPass);
    if (! std::isfinite (position) || ! mayMove (low, hand) || ! mayMove (high, hand)) return false;

    position = std::clamp (position, -1.0f, 1.0f);
    set (low, hertzAt (-position, lowPassOff, lowPassEnd), hand);
    set (high, hertzAt (position, highPassOff, highPassEnd), hand);
    channels[(std::size_t) deck].filter = position;
    return true;
}

float Knobs::filter (int deck) const
{
    if (const auto& held = channels[(std::size_t) deck].filter) return *held;
    const float left = positionAt (value (engine::deckParam (deck, DeckParam::lowPass)), lowPassOff, lowPassEnd);
    const float right = positionAt (value (engine::deckParam (deck, DeckParam::highPass)), highPassOff, highPassEnd);
    return left > right ? -left : right;
}

//==============================================================================
void Knobs::trackLoaded (int deck)
{
    auto& channel = channels[(std::size_t) deck];
    const bool hasPlan = desk.link.planIsRunning();
    channel.isOff = {};
    channel.isSolo = {};
    channel.switchedBy.reset();
    channel.keyIsSynced = false;
    applySwitches (deck);

    for (int i = 0; i < engine::numDeckParams; ++i)
    {
        const ParamId p { (std::uint8_t) deck, (std::uint8_t) i };
        const auto param = (DeckParam) i;
        auto& slot = slotOf (p);

        const bool isOfTrack = param == DeckParam::trim || param == DeckParam::semitones || (param >= DeckParam::drums && param <= DeckParam::vocals);
        const bool isMixer = param >= DeckParam::low && param <= DeckParam::lowPass;
        const bool resets = isOfTrack || (isMixer && desk.settings.resetsMixerOnLoad);

        if (resets && ! hasPlan)
        {
            if (i == (int) DeckParam::lowPass || i == (int) DeckParam::highPass) channel.filter.reset();
            slot.owner.reset();
            release (p, 0);
        }
        else if (hasPlan && (resets || ! slot.owner))
        {
            // The lanes of the plan are for another track.
            slot.value = resets ? engine::infoFor (p).defaultValue : desk.link.snapshot().value (p);
            slot.owner = Hand::person;
            slot.isLoaded = true;
            send (p, slot.value);
        }
    }
}

void Knobs::copyTrackSettings (int from, int to)
{
    auto &source = channels[(std::size_t) from], &target = channels[(std::size_t) to];

    for (auto param : { DeckParam::drums, DeckParam::bass, DeckParam::melody, DeckParam::vocals, DeckParam::semitones })
    {
        const auto p = engine::deckParam (from, param);
        const auto& slot = slotOf (p);
        const float present = slot.owner ? slot.value : slot.isSilenced ? 1 : desk.link.snapshot().value (p);
        if (present != engine::infoFor (p).defaultValue) set (engine::deckParam (to, param), present, Hand::person);
    }

    std::copy_n (source.isOff.begin(), numStems, target.isOff.begin());
    target.isSolo = source.isSolo;
    target.switchedBy = source.switchedBy;
    applySwitches (to);
}

void Knobs::describe (int deck, DeckStatus& s) const
{
    const auto& channel = channels[(std::size_t) deck];
    std::copy_n (channel.isOff.begin(), numStems, s.isMuted.begin());
    std::copy_n (channel.isOff.begin() + numStems, numBands, s.isKilled.begin());
    s.isSoloed = channel.isSolo;
}
}
