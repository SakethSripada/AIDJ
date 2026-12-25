#include "Notices.h"

namespace spritz::app
{
Notice noticeFor (const Situation& s)
{
    using State = devices::CardStatus::State;
    using Does = Notice::Does;

    if (s.card.state == State::lost)
    {
        Notice n { s.card.name + " is disconnected. The set waits for it", {} };
        if (! s.usualCard.empty() && s.usualCard != s.card.name) n.choices.push_back ({ "Use " + s.usualCard, Does::useUsualCard });
        n.choices.push_back ({ "Choose", Does::openSettings });
        return n;
    }

    if (s.card.state == State::closed) return { s.card.problem.empty() ? "No sound card is open" : s.card.problem, { { "Choose", Does::openSettings } } };
    if (s.isInterrupted) return { "The set was interrupted" + (s.track.empty() ? "" : ". It goes on with " + s.track), { { "Continue", Does::goOn }, { "End it", Does::endSet } } };
    if (s.card.state == State::waiting) return { s.card.name + " is back", { { "Continue", Does::goOn } } };
    if (! s.card.headphonesProblem.empty()) return { s.card.headphonesProblem, { { "Choose", Does::openSettings } } };
    return {};
}
}
