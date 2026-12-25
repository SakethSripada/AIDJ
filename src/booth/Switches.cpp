#include "booth/Deck.h"
#include "booth/Knobs.h"
#include "music/Key.h"
#include <algorithm>
#include <cmath>

/** The buttons of the mixer: mutes, solos, kills, headphones and the key. */
namespace spritz::booth
{
using engine::DeckParam;
using engine::ParamId;

namespace { constexpr double momentarySeconds = 0.3; }  // held for longer, a switch goes back when it is let go of

ParamId Knobs::switched (int deck, int number)
{
    return number < numStems ? engine::stemGain (deck, (Stem) number) : engine::deckParam (deck, (DeckParam) ((int) DeckParam::low + number - numStems));
}

std::optional<int> Knobs::switchOf (ParamId p)
{
    if (p.isMaster()) return std::nullopt;
    for (int i = 0; i < numSwitches; ++i)
        if (switched (p.scope, i) == p) return i;
    return std::nullopt;
}

bool* Knobs::switchOf (int deck, Button b, int argument)
{
    auto& channel = channels[(std::size_t) deck];
    if (b == Button::killLow || b == Button::killMid || b == Button::killHigh)  return &channel.isOff[(std::size_t) (numStems + (int) b - (int) Button::killLow)];
    if (argument < 0 || argument >= numStems)                                   return nullptr;
    return b == Button::soloStem ? &channel.isSolo[(std::size_t) argument] : &channel.isOff[(std::size_t) argument];
}

/** A solo lies over the mutes, and both over the levels. */
void Knobs::applySwitches (int deck)
{
    auto& channel = channels[(std::size_t) deck];
    const bool hasSolo = std::any_of (channel.isSolo.begin(), channel.isSolo.end(), [] (bool s) { return s; });

    for (int i = 0; i < numSwitches; ++i)
    {
        const auto p = switched (deck, i);
        auto& slot = slotOf (p);
        const bool isSilent = hasSolo && i < numStems ? ! channel.isSolo[(std::size_t) i] : channel.isOff[(std::size_t) i];
        if (isSilent == slot.isSilenced) continue;

        slot.isSilenced = isSilent;
        if (isSilent)           send (p, 0);
        else if (slot.owner)    send (p, slot.value);
        else                    release (p, 0);
    }
}

bool Knobs::press (int deck, Button b, int argument, Hand hand)
{
    desk.decks[(std::size_t) deck]->say ({});

    switch (b)
    {
        case Button::keyDown:       return shiftKey (deck, std::round (value (engine::deckParam (deck, DeckParam::semitones))) - 1, hand);
        case Button::keyUp:         return shiftKey (deck, std::round (value (engine::deckParam (deck, DeckParam::semitones))) + 1, hand);
        case Button::keyReset:      return shiftKey (deck, 0, hand);
        case Button::keySync:       return syncKey (deck, hand);
        case Button::headphones:    return pressHeadphones (deck, argument == 1, hand);
        default:                    return pressSwitch (deck, b, argument, hand);
    }
}

bool Knobs::pressSwitch (int deck, Button b, int argument, Hand hand)
{
    auto* const isOn = switchOf (deck, b, argument);
    if (isOn == nullptr) return false;

    const bool isStem = b == Button::muteStem || b == Button::soloStem;
    const auto& on = *desk.decks[(std::size_t) deck];
    if (isStem && on.currentTrack() == nullptr) return false;
    if (isStem && ! (on.sound() != nullptr ? on.sound()->stems() > 1 : on.currentTrack()->hasStems)) return refuse (deck, "This track hasn't been separated into stems yet");

    auto& channel = channels[(std::size_t) deck];
    if (hand == Hand::agent && channel.switchedBy == Hand::person) return refuse (deck, "The human has set the switches of this deck");
    if (! mayMove (switched (deck, isStem ? argument : numStems + (int) b - (int) Button::killLow), hand)) return false;

    const auto holder = std::find_if (pressed.begin(), pressed.end(), [&] (const Pressed& p) { return p.deck == deck && p.button == b && p.argument == argument; });
    if (holder != pressed.end())
    {
        ++holder->count;
        return true;
    }

    pressed.push_back ({ deck, argument, b, hand, 1, desk.seconds, *isOn });

    // The plan has this stem out already, so whoever presses wants to hear it.
    if (b == Button::muteStem && ! *isOn && value (switched (deck, argument)) < inaudible && ! slotOf (switched (deck, argument)).isSilenced)
        return set (switched (deck, argument), 1, hand);

    *isOn = ! *isOn;
    applySwitches (deck);
    const bool isAny = std::any_of (channel.isOff.begin(), channel.isOff.end(), [] (bool s) { return s; })
        || std::any_of (channel.isSolo.begin(), channel.isSolo.end(), [] (bool s) { return s; });
    channel.switchedBy = isAny ? std::optional (hand) : std::nullopt;
    return true;
}

void Knobs::release (int deck, Button b, int argument, Hand)
{
    const auto holder = std::find_if (pressed.begin(), pressed.end(), [&] (const Pressed& p) { return p.deck == deck && p.button == b && p.argument == argument; });
    if (holder == pressed.end() || --holder->count > 0) return;

    const auto was = *holder;
    pressed.erase (holder);
    auto* const isOn = switchOf (deck, b, argument);
    if (isOn == nullptr || desk.seconds - was.at < momentarySeconds) return;
    *isOn = was.before;
    applySwitches (deck);
}

void Knobs::releaseAll()
{
    while (true)
    {
        const auto p = std::find_if (pressed.begin(), pressed.end(), [] (const Pressed& x) { return x.hand == Hand::person; });
        if (p == pressed.end()) return;
        p->count = 1;
        release (p->deck, p->button, p->argument, p->hand);
    }
}

//==============================================================================
bool Knobs::pressHeadphones (int deck, bool only, Hand hand)
{
    const auto cue = [] (int d) { return engine::deckParam (d, DeckParam::cue); };
    const bool isOn = value (cue (deck)) > 0.5f;

    if (only)
        for (int d = 0; d < (int) desk.decks.size(); ++d)
            if (d != deck && value (cue (d)) > 0.5f) set (cue (d), 0, hand);

    return set (cue (deck), only || ! isOn ? 1.0f : 0.0f, hand);
}

bool Knobs::shiftKey (int deck, float semitones, Hand hand)
{
    if (desk.decks[(std::size_t) deck]->currentTrack() == nullptr) return false;
    const auto p = engine::deckParam (deck, DeckParam::semitones);
    if (std::abs (semitones) > engine::infoFor (p).max) return refuse (deck, "The key goes up and down by 12 semitones");
    return set (p, semitones, hand);
}

namespace
{
/** The key of a track as it is heard, and how far its pitch is from that key, in semitones. */
struct Sounding { Key key; double off = 0; };

std::optional<Sounding> soundingKey (const Deck& d, double shift)
{
    const auto& track = d.currentTrack();
    if (track == nullptr) return std::nullopt;

    const auto key = track->analysis != nullptr && track->analysis->key ? track->analysis->key : Key::parse (track->fileKey);
    if (! key) return std::nullopt;

    double pitch = shift + (track->analysis != nullptr ? (double) track->analysis->tuningCents / 100 : 0);
    if (! d.state().keyLock && d.tempo() > 0) pitch += 12 * std::log2 (d.tempo());
    const int whole = (int) std::lround (pitch);
    return Sounding { key->transposed (whole), pitch - whole };
}
}

bool Knobs::syncKey (int deck, Hand hand)
{
    auto& channel = channels[(std::size_t) deck];
    const auto& mine = *desk.decks[(std::size_t) deck];
    if (mine.currentTrack() == nullptr) return false;
    if (channel.keyIsSynced) return shiftKey (deck, 0, hand);

    // The deck that is heard counts, and of several the one that the tempo is from.
    const Deck* other = nullptr;
    const auto rank = [] (const Deck& d) { return std::pair (d.isAudible(), d.heardFor()); };
    for (const auto& d : desk.decks)
        if (d->index != deck && d->state().isPlaying && d->currentTrack() != nullptr && (other == nullptr || rank (*d) > rank (*other))) other = d.get();
    if (other == nullptr) return refuse (deck, "Nothing else is playing that the key could fit to");

    const auto wanted = soundingKey (*other, value (engine::deckParam (other->index, DeckParam::semitones))), present = soundingKey (mine, 0);
    if (! wanted || ! present) return refuse (deck, "The key of " + std::string (wanted ? "this track" : "the other track") + " isn't known");

    const auto shift = shiftToMatch (present->key, wanted->key);
    if (! shift) return refuse (deck, "No shift of up to 2 semitones makes the keys fit");

    // Less than this nobody hears, and shifting costs some quality.
    constexpr double fineEnough = 0.1;
    const double cents = wanted->off - present->off;
    const bool isSet = shiftKey (deck, (float) (*shift + (std::abs (cents) > fineEnough ? cents : 0)), hand);
    channel.keyIsSynced = isSet;
    return isSet;
}
}
