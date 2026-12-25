#pragma once

#include "booth/Deck.h"

namespace spritz::booth
{
/** Which deck is shown as the one that the tempo comes from. Only a label: the tempo belongs to the set, and
    doesn't change when the label moves. */
class TempoSource
{
public:
    void update (std::vector<std::unique_ptr<Deck>>&);
    void choose (int deck)                              { source = deck; isChosen = true; }

private:
    int source = -1;
    bool isChosen = false;                              // by hand, until it stops
};
}
