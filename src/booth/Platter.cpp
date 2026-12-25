#include "booth/Deck.h"
#include <algorithm>
#include <cmath>

/** A hand on the platter, and playing backward. */
namespace spritz::booth
{
void Deck::scratch (float rate, Hand hand)
{
    if (track == nullptr || ! std::isfinite (rate) || ! take (hand)) return;

    if (! now->isScratching) playsAfterPlatter = now->isPlaying;
    isReversing = false;
    now.send (engine::Scratch { (std::uint8_t) index, std::clamp (rate, -32.0f, 32.0f) }, [rate] (DeckNow& n)
    {
        n.isScratching = true;
        n.isPlaying = n.isBraking = false;
        n.rate = (double) rate;
    });
}

void Deck::endScratch()
{
    if (now->isScratching && ! isReversing) letGoOfPlatter();
}

void Deck::letGoOfPlatter()
{
    // Without quantize the hand decides where the beats fall, and the deck only keeps the tempo.
    if (playsAfterPlatter && now->locksPhase && ! now->slip && ! quantizes()) setSync (true, false);

    now.send (engine::EndScratch { (std::uint8_t) index }, [this] (DeckNow& n)
    {
        if (n.slip && playsAfterPlatter) n.seconds = n.slipSeconds;
        n.isScratching = false;
        n.isPlaying = playsAfterPlatter;
        n.rate = playsAfterPlatter ? tempo() : 0;
    });

    if (! playsAfterPlatter) restoreLock();
}

void Deck::pressReverse (Hold& hold)
{
    const bool isToggle = hold.argument == 1;

    if (isReversing)
    {
        if (isToggle) endReverse();
        return;
    }

    if (! now->isPlaying || previewing) return;
    settle();

    // Held, it only covers something: the track goes on underneath.
    if (! isToggle)
    {
        startSlip();
        hold.release = Hold::Release::endReverse;
    }

    const double rate = tempo();
    playsAfterPlatter = isReversing = true;
    now.send (engine::Scratch { (std::uint8_t) index, (float) -rate }, [rate] (DeckNow& n)
    {
        n.isScratching = true;
        n.isPlaying = false;
        n.rate = -rate;
    });
}

void Deck::endReverse()
{
    if (! std::exchange (isReversing, false)) return;
    for (auto& h : holds)
        if (h.release == Hold::Release::endReverse) h.release = Hold::Release::nothing;

    letGoOfPlatter();
    if (! wantsSlip) dropSlip();
}
}
