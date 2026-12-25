#include "Outbox.h"
#include <algorithm>
#include <tuple>
#include <utility>

namespace spritz::midi
{
namespace
{
constexpr double burst = 24;                        // messages that may go at once after a pause

/** A long message takes the time of several. */
double costOf (const Bytes& b)                      { return std::max (1.0, (double) b.size() / 3); }
}

void Outbox::show (Address a, int value, Priority priority)
{
    auto& lamp = lamps[a];
    lamp.wanted = value;
    lamp.priority = priority;
}

void Outbox::send (Bytes b)
{
    if (! b.empty()) messages.push_back (std::move (b));
}

void Outbox::forget (Address a)
{
    if (const auto found = lamps.find (a); found != lamps.end()) found->second.sent = -1;
}

void Outbox::forgetAll()
{
    for (auto& [address, lamp] : lamps) lamp.sent = -1;
}

void Outbox::darken (int value)
{
    for (auto& [address, lamp] : lamps) lamp.wanted = value;
}

bool Outbox::isEmpty() const
{
    return messages.empty() && std::all_of (lamps.begin(), lamps.end(), [] (auto& l) { return l.second.wanted == l.second.sent; });
}

std::vector<Bytes> Outbox::take (double now)
{
    if (filledAt < 0) budget = burst;
    else budget = std::min (burst, budget + (now - filledAt) * rate);
    filledAt = now;

    std::vector<Bytes> result;
    while (! messages.empty() && budget > 0)
    {
        budget -= costOf (messages.front());
        result.push_back (std::move (messages.front()));
        messages.pop_front();
    }
    if (budget < 1) return result;

    std::vector<std::pair<const Address, Entry>*> due;
    for (auto& lamp : lamps)
        if (lamp.second.wanted != lamp.second.sent && now - lamp.second.sentAt >= lampSeconds)
            due.push_back (&lamp);

    // The one that has waited longest first, so that a busy lamp can't starve the others.
    std::sort (due.begin(), due.end(), [] (auto* a, auto* b)
               { return std::tie (a->second.priority, a->second.sentAt, a->first) < std::tie (b->second.priority, b->second.sentAt, b->first); });

    for (auto* lamp : due)
    {
        if (budget < 1) break;
        budget -= 1;
        lamp->second.sent = lamp->second.wanted;
        lamp->second.sentAt = now;
        result.push_back (toBytes (lamp->first, lamp->second.wanted));
    }
    return result;
}
}
