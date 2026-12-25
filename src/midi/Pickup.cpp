#include "Pickup.h"
#include <algorithm>
#include <cmath>

namespace spritz::midi
{
namespace
{
constexpr float near = 3.0f / 128;              // close enough to pick up without anybody hearing it
constexpr float touch = 2.0f / 127;              // less than this is no intention to take over
constexpr double fastHand = 0.05;               // a hand that has it and is this quick keeps it
constexpr double pause = 0.3;                   // after which a movement is a new one
}

Pickup::Answer Pickup::move (double now, float hand, float value, float step)
{
    if (! isKnown)
    {
        // The first message after connecting only says where it stands.
        isKnown = true;
        rest = last = hand;
        sent = value;
        isPickedUp = takeover == Takeover::pickup && std::abs (hand - value) <= near;
        if (takeover != Takeover::jump) return {};
    }

    // Worn faders send a step up and down by themselves. That isn't a hand.
    const bool isMoving = now - movedAt < pause;
    if (! isMoving && std::abs (hand - rest) < 1.5f * step) return {};
    if (! isMoving) rest = last;

    const auto before = last;
    const bool isContinuous = now - movedAt < 0.1;
    last = hand;
    movedAt = now;
    hasMoved = true;

    if (takeover == Takeover::jump) return follow (now, hand);

    // What was sent a moment ago may not have arrived in `value` yet.
    const bool isQuick = isPickedUp && now - followedAt < fastHand;
    if (isQuick) return follow (now, hand);
    if (isPickedUp && std::abs (value - sent) > near / 4) isPickedUp = false;

    // Somewhere on the way it may have been at the value, but only if it came from where it was last seen just now.
    const bool isThere = std::abs (hand - value) <= near;
    const bool wentOver = isContinuous && (before - value) * (hand - value) < 0;
    if (isPickedUp || isThere || wentOver) return follow (now, hand);

    if (takeover == Takeover::catchUp)
    {
        const auto from = now - followedAt < fastHand ? sent : value;
        const auto position = std::clamp (from + (hand > before ? (1 - from) * (hand - before) / std::max (step, 1 - before)
                                                                : from * (hand - before) / std::max (step, before)), 0.0f, 1.0f);
        sent = position;
        followedAt = now;
        return { true, position, true };
    }

    return { false, value, std::abs (hand - rest) > touch };
}

Pickup::Answer Pickup::follow (double now, float position)
{
    isPickedUp = true;
    sent = position;
    followedAt = now;
    return { true, position, true };
}

void Pickup::forget()
{
    isPickedUp = hasMoved = false;
    movedAt = followedAt = -100;
    rest = last;
}
}
