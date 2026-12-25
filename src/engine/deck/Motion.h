#pragma once

#include "engine/deck/Course.h"
#include "engine/time/SetTime.h"
#include "music/BeatGrid.h"

namespace spritz::engine
{
/** How a deck moves while hands play it, and its loop. A plain value: a copy goes on by itself in the
    same way, which is what slip and a sound that fades out need.

    While it follows the set, the beat of the track is worked out from the beat of the set, so it can't
    drift. Otherwise the position is the sum of its rate. */
class Motion final : public Course
{
public:
    enum class Mode : std::uint8_t { stopped, playing, braking, scratching };

    struct Loop
    {
        bool isOn = false;
        double startBeat = 0, beats = 0;                // of the track
        double start = 0, length = 0;                   // the same in frames of the recording
        bool isInside = false;                          // it was entered, so going backward stays in it too
    };

    /** What a change means for the sound. */
    enum class Effect : std::uint8_t
    {
        none,
        retaped,                                        // the tape changed somewhere ahead
        moved                                           // the position jumped, or playing began or ended
    };

    Motion() = default;
    Motion (const SetTime&, const BeatGrid&, double sampleRate, Frame length);

    double tapeAt (double ahead) const noexcept override    { return placeAt (ahead).tape; }
    Piece pieceAt (Frame tape) const noexcept override;

    /** By one quantum. */
    void advance() noexcept;

    /** Goes on where a plan played: at a frame of the recording and of the tape, with so many beats of the
        track to one of the set. A loop has already been entered. */
    void takeOver (double source, double tape, double beatsPerSetBeat, double rate, double loopLength, double loopEnd);

    /** Whether it follows the set belongs to the deck, not to the track. */
    void takeSettingsFrom (const Motion& other)         { follow = other.follow; lock = other.lock; }

    /** From now on by an equal grid that somebody else keeps. */
    void useGrid (const BeatGrid& g)                    { grid = &g; }

    Effect play();
    Effect stop (double brakeSeconds, double spinRate = 0);
    Effect jump (double toBeat, double keepPhaseOf, double meantAtBeat);
    Effect jumpBy (double beats);
    Effect setSync (bool follow, bool lock, double ratio);
    Effect setLoop (bool on, double startBeat, double beats);
    Effect scratch (double rate);
    Effect endScratch();
    void setRate (double);
    void nudge (double beats)                           { if (currentMode == Mode::playing) nudgeLeft += beats; }
    void bend (double amount);

    /** The beats of the set were renumbered, by a new plan. Playing goes on, in phase or not. */
    void setBeatsMoved (double by);

    double source() const                               { return placeAt (0).source; }
    double beat() const                                 { return grid->beatAt (source() / sampleRate); }
    double rate() const                                 { return (tapeAt (quantum) - tapeAt (0)) / quantum; }

    /** The beat of the set that would be in phase with where this is. */
    double setBeatInPhase() const                       { return (beat() - offset) / ratio; }
    /** The beat and the tempo of the set that would go with where this is and how fast it plays. */
    double setBeatHere() const                          { return beat() / ratio; }
    double setTempoHere() const                         { return playingRate() * grid->bpmAt (beat()) / ratio; }
    /** The next place of the tape where it jumps. */
    Frame nextSeam() const                              { return pieceAt ((Frame) std::floor (tapeAt (0))).end; }

    /** Its rate if it played, also while it stands. */
    double playingRate() const;

    const Loop& loop() const                            { return activeLoop; }
    double phaseOffset() const                          { return offset; }
    Mode mode() const                                   { return currentMode; }
    bool isMoving() const                               { return currentMode != Mode::stopped; }
    bool hasGrid() const                                { return grid != nullptr && grid->isValid(); }
    bool followsTempo() const                           { return follow && grid->isValid(); }
    bool locksPhase() const                             { return followsTempo() && lock; }
    bool hasEnded() const                               { return ended; }
    bool hasReachedEnd() const                          { return ! isMoving() && position >= length; }

    /** For playing without a stretcher: rates change by the moment, or it is a buzz more than a loop. */
    bool isUnsteady() const;

private:
    struct Place { double source, tape, beat; double rounds; };

    Place placeAt (double ahead) const noexcept;
    bool isSynced() const                               { return currentMode == Mode::playing && followsTempo(); }
    double framesAt (double beat) const                 { return grid->secondsAt (beat) * sampleRate; }
    double beatsPerFrame() const;                       // of the track, while synced
    double driftIn (double frames) const;               // by which bending and nudging move it, in beats
    double wrapped (double rounds) const                { return activeLoop.isInside ? rounds : std::max (0.0, rounds); }

    void moveTo (double source);
    void moveToBeat (double beat);
    void startSynced (double beat);
    void beginPlaying (double beat);
    double stayingInside (double beat) const;
    double beatInPhase (double beat) const;             // the closest that falls on the beats of the set
    double nextInPhase (double beat) const;             // not before this one, and the same without a lock

    const SetTime* time = nullptr;
    const BeatGrid* grid = nullptr;
    double sampleRate = 44100, length = 0;

    Mode currentMode = Mode::stopped;
    bool follow = false, lock = false, ended = false, wasPlaying = false;
    double ratio = 1;                                   // beats of the track to one of the set

    double phase = 0;                                   // synced: the track's beat at beat 0 of the set
    double offset = 0;                                  // the part of it that hands added
    double position = 0;                                // otherwise, in frames of the recording
    double ownRate = 1;                                 // when it doesn't follow
    Ramp speed { 1, 1, 0 }, bending;
    double nudgeLeft = 0;                               // in beats

    Loop activeLoop;
    double tapeOffset = 0;                              // from the recording to the tape, before the loop's first round
    double round = 0;                                   // of the loop
};
}
