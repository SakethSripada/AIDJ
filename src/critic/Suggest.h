#pragma once

#include "critic/Critic.h"

namespace spritz::critic
{
/** Looks for good ways from an item to another track: where to leave, where to enter, how long, in which
    style. First by rules on hundreds of candidates, then by rendering and measuring the best few. */
struct SuggestRequest
{
    plan::SetPlan plan;
    int from = 0;                               // the item to leave
    TrackId to = 0;
    std::string style;                          // empty: any that suits
    double earliestBar = 0;                     // of the outgoing track; nothing may begin before it
    double latestBar = 0;                       // of the outgoing track; nothing may begin after it. 0: up to its end
    int count = 3;
    int renders = 6;                            // 0: judged by rules alone, which takes milliseconds
};

struct Suggested
{
    plan::Mix mix;                              // complete, with the style's lanes. Its ids are the caller's to set
    double tempoRatio = 1;                      // for the item of the new track: 0.5 or 2 if its beats count half or double
    int semitones = 0;                          // likewise, if it has to be transposed
    double score = 0;                           // 0 to 100
    std::string reason;                         // for people: "drop on drop, both in 8A, no vocals together"
    Report report;                              // empty without rendering
};

/** Best first, and different from one another. Empty if nothing is acceptable. */
Result<std::vector<Suggested>> suggest (const SuggestRequest&, const Sources&, const std::function<bool (double)>& keepGoing = {});
}
