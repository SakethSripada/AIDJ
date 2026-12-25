#pragma once

#include <span>
#include <vector>

namespace spritz
{
/** Where the beats of a track are.

    Beat 0 is the first downbeat, so bar 1 starts at beat 0 and whatever comes before it has
    negative beats. Between two anchors the tempo is constant; before the first and after the
    last it goes on unchanged. A steady track has two anchors, one played by a drummer has one
    for every few bars. Times are in seconds, so a grid doesn't depend on a sample rate. */
class BeatGrid
{
public:
    struct Anchor
    {
        double beat = 0, seconds = 0;
        bool operator== (const Anchor&) const = default;
    };

    /** No beats are known. isValid() is false, and one beat counts as half a second. */
    BeatGrid();

    static BeatGrid steady (double firstDownbeatSeconds, double bpm);

    /** At least two, strictly increasing in both; otherwise the grid is not valid. */
    static BeatGrid fromAnchors (std::vector<Anchor>);

    bool isValid() const                        { return valid; }
    bool isSteady() const                       { return anchors.size() == 2; }
    std::span<const Anchor> points() const      { return anchors; }

    double secondsAt (double beat) const;
    double beatAt (double seconds) const;
    double bpmAt (double beat) const;

    /** The tempo that most of the track has. */
    double bpm() const;

    int beatsPerBar = 4;

    BeatGrid shiftedBy (double seconds) const;
    /** Moves beat 0 by whole beats, so that another beat starts the bar. */
    BeatGrid withDownbeatMoved (int beats) const;
    BeatGrid scaled (double factor) const;      // 2: twice as many beats in the same time

    bool operator== (const BeatGrid&) const = default;

private:
    std::vector<Anchor> anchors;
    bool valid = false;
};
}
