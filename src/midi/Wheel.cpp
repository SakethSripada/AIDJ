#include "Wheel.h"
#include <algorithm>
#include <cmath>

namespace spritz::midi
{
namespace
{
constexpr double pushPerTurn = 0.144;           // seconds that a playing deck is moved by a turn of the rim
constexpr double searchBeatsPerTurn = 8;        // with SHIFT
constexpr double step = 0.001;                  // of the estimate
constexpr double slow = 0.15;                   // the speed at which a wheel that was let go is left to the deck
constexpr double lost = 30;                     // nobody holds a record this long; the message of the release got lost
}

void Wheel::touch (Desk& desk, int deck, bool isDown, bool canScratch, double now)
{
    heardAt = now;

    if (! isDown)
    {
        // The wheel may be spinning still. tick() lets go once it is slow.
        isTouched = false;
        return;
    }

    if (isTouched && isScratching && scratched == deck) return;
    if (isScratching && scratched != deck) end (desk);
    if (! canScratch) return;

    const auto view = desk.deck (deck);
    if (! view.isLoaded) return;

    // Touched again while it was still spinning, it stops where it is now.
    scratched = deck;
    isTouched = isScratching = true;
    anchor = view.seconds;
    turned = smoothed = speed = 0;
    smoothedAt = tickedAt = slowSince = now;
    place = anchor;
    isAnchored = false;
    sent = 0;
    desk.scratch (deck, 0);
}

void Wheel::turn (Desk& desk, int deck, double turns, bool isShifted, double now)
{
    if (isScratching && scratched == deck)
    {
        smooth (now);
        turned += turns * secondsPerTurn;
        heardAt = now;
        return;
    }

    const auto view = desk.deck (deck);
    if (! view.isLoaded) return;

    if (view.isPlaying)
    {
        // An amount for each tick and not a speed, so that it doesn't matter how fast they come.
        const auto bpm = view.bpm > 0 ? view.bpm : 120.0;
        desk.nudge (deck, turns * pushPerTurn * (isShifted ? 0.25 : 1.0) * bpm / 60);
        return;
    }

    // The deck reports where it is some milliseconds late, so quick ticks add up here and not there.
    const bool goesOn = searched == deck && now - searchedAt < 0.3;
    const auto from = goesOn ? searchedTo : view.seconds;
    const auto perTurn = isShifted && view.bpm > 0 ? searchBeatsPerTurn * 60 / view.bpm : secondsPerTurn;
    searched = deck;
    searchedAt = now;
    searchedTo = std::max (0.0, from + turns * perTurn);
    if (view.length > 0) searchedTo = std::min (searchedTo, view.length);
    desk.seek (deck, searchedTo);
}

void Wheel::smooth (double now)
{
    // An alpha-beta filter: ticks are coarse, and a speed taken from single ones would sound like a zipper.
    constexpr double alpha = 1.0 / 8, beta = alpha / 32;
    smoothedAt = std::max (smoothedAt, now - 0.25);

    for (; smoothedAt + step <= now; smoothedAt += step)
    {
        smoothed += speed * step;
        const auto off = turned - smoothed;
        smoothed += alpha * off;
        speed += beta / step * off;
    }
}

void Wheel::tick (Desk& desk, double now)
{
    if (! isScratching) return;
    smooth (now);

    const bool isSpent = ! isTouched && (std::abs (speed) < slow || now - heardAt > 1);
    if (isSpent || (isTouched && now - heardAt > lost))
    {
        end (desk);
        return;
    }

    // The speed alone would lose the spot after a few strokes, so what is missing to the place where the hand is
    // comes on top. The deck reports some milliseconds late: only at rest does it say where it is.
    place += sent * (now - tickedAt);
    tickedAt = now;
    if (std::abs (sent) > 0.02f) slowSince = now;
    if (now - slowSince > 0.06)
    {
        const auto reported = desk.deck (scratched).seconds;
        if (! isAnchored) anchor += reported - place;
        isAnchored = true;
        place = reported;
    }

    constexpr double catchUp = 0.05;
    const auto missing = anchor + smoothed - place;
    auto rate = speed + std::clamp (missing / catchUp, -2.0, 2.0);
    if (std::abs (speed) < 0.002 && std::abs (missing) < 0.0001) rate = 0;

    if (std::abs ((float) rate - sent) < 0.0002f && (rate != 0 || sent == 0)) return;
    sent = (float) rate;
    desk.scratch (scratched, sent);
}

void Wheel::end (Desk& desk)
{
    if (isScratching) desk.endScratch (scratched);
    isTouched = isScratching = false;
}
}
