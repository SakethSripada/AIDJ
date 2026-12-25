#pragma once

#include "music/BeatGrid.h"
#include <optional>
#include <vector>

namespace spritz::ui
{
/** A beat grid while somebody corrects it by hand. Nothing changes for the engine or the library until it is
    saved, so lines can be moved while the track is on air. Places are seconds of the track. */
class GridEdit
{
public:
    GridEdit() = default;
    /** `guess` is the tempo to begin with if there is no grid yet. */
    explicit GridEdit (const BeatGrid&, double guess = 0.0);

    const BeatGrid& grid() const                { return now; }
    bool isChanged() const                      { return ! (now == original); }

    void shift (double seconds);
    /** The nearest line comes here. */
    void beatHere (double seconds);
    /** The nearest line begins the bar. No line moves. */
    void downbeatHere (double seconds);
    void scale (double factor);                 // 2: twice as many lines. The first downbeat stays
    /** Keeps the first line where it is and moves the lines around `at`, so that an error that grows goes away. */
    void stretch (double at, double seconds);
    void setTempo (double bpm);

    /** A tap in time with the music. `clock` is any clock in seconds, `rate` the speed of the deck.
        From the fourth on the tempo follows, and the nearest line comes to the tap. */
    void tap (double clock, double at, double rate);
    int taps() const                            { return (int) times.size(); }

    /** Many small steps, such as those of a drag, are undone as one. */
    void begin();
    void undo();
    bool canUndo() const                        { return ! before.empty(); }

private:
    BeatGrid original, now;
    std::vector<BeatGrid> before;
    std::vector<double> times;

    void change (const BeatGrid&);
};
}
