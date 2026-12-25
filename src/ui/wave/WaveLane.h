#pragma once

#include "ui/Source.h"
#include "ui/plan/PlannedMoves.h"

namespace spritz::ui
{
/** The one axis of all waves: beats of the set. */
struct WaveAxis
{
    double beatAtPlayhead = 0;                  // what is heard now, plus how far somebody looks ahead
    double pixelsPerBeat = 34;                  // pixels of the screen if used for painting, ours for the mouse
    double playheadX = 0;

    double toX (double setBeat) const           { return playheadX + (setBeat - beatAtPlayhead) * pixelsPerBeat; }
    double toBeat (double x) const              { return beatAtPlayhead + (x - playheadX) / pixelsPerBeat; }
};

/** A part of a track that runs evenly along the axis. Jumps, loops and tempo changes begin a new one. */
struct WaveStretch
{
    double startBeat = 0, endBeat = 0;          // of the set
    double startSeconds = 0, endSeconds = 0;    // of the track
    int item = 0;                               // of the plan, 0 for what a hand plays
    bool isAhead = false;                       // it isn't sounding yet

    double secondsPerBeat() const               { return (endSeconds - startSeconds) / (endBeat - startBeat); }
    double secondsAt (double setBeat) const     { return startSeconds + (setBeat - startBeat) * secondsPerBeat(); }
    double beatAt (double seconds) const        { return startBeat + (seconds - startSeconds) / secondsPerBeat(); }
    bool holds (double seconds) const           { return seconds >= startSeconds && seconds < endSeconds; }
};

/** What the lane of one deck shows in one frame. */
struct WaveLane
{
    struct Part { TrackRef track; std::vector<WaveStretch> stretches; };

    int deck = 0;
    juce::String state;                         // "Playing", "In 3 bars", "Held", "Empty"
    std::vector<Part> parts;                    // usually one: a deck may have its next track planned already
    SoundGains gains;                           // now
    bool isTaken = false, isSounding = false;

    /** All that can be seen between two beats of the set. What a hand holds is drawn `shift` beats later than it
        is heard, while it slides to the playhead. */
    static WaveLane of (Source&, const PlannedMoves&, int deck, double fromBeat, double toBeat, double shift = 0.0);
};

SoundGains gainsOf (const engine::Snapshot&, int deck);
}
