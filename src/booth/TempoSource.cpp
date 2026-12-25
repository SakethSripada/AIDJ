#include "booth/TempoSource.h"

namespace spritz::booth
{
namespace
{
int rankOf (const Deck& d)
{
    if (d.currentTrack() == nullptr || ! d.hasGrid() || ! d.state().followsTempo || d.isPreviewing()) return 0;
    return ! d.state().isMoving() ? 1 : ! d.isAudible() ? 2 : 3;
}
}

void TempoSource::update (std::vector<std::unique_ptr<Deck>>& decks)
{
    const int present = source >= 0 && source < (int) decks.size() ? rankOf (*decks[(std::size_t) source]) : 0;
    isChosen = isChosen && present >= 2;

    if (! isChosen)
    {
        const Deck* best = present > 0 ? decks[(std::size_t) source].get() : nullptr;

        for (const auto& d : decks)
        {
            if (rankOf (*d) == 0) continue;
            const int difference = best != nullptr ? rankOf (*d) - rankOf (*best) : 1;
            if (difference > 0 || (difference == 0 && best->index != source && d->heardFor() > best->heardFor())) best = d.get();
        }

        source = best != nullptr ? best->index : -1;
    }

    for (const auto& d : decks) d->showAsSource (d->index == source);
}
}
