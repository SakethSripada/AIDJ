#pragma once

#include "engine/deck/Fade.h"
#include "engine/deck/Motion.h"
#include "engine/deck/PlannedCourse.h"
#include "engine/deck/StretchVoice.h"
#include "engine/mixer/Mixer.h"

namespace spritz::engine
{
/** The sound of a track, and what keeps it in memory. */
struct Sound
{
    ParcelRef keeper;
    const PcmAsset* asset = nullptr;
    ParcelRef gridKeeper {};                            // for the hands: their motion points to a grid
};

/** What the decks of an engine share. */
struct DeckTools
{
    const SetTime& time;
    const PlanView& plans;
    StretcherPool& stretchers;
    TapeReader& reader;
    const Workspace& work;
    double sampleRate;
    Frame clock = 0;                                    // rendered frames
    int spareGrains = 0;                                // how many more stretchers may make in this quantum to get ready
};

/** How the pitch is treated in this quantum. */
struct PitchSetting
{
    bool keyLock = true;
    float semitones = 0;
};

/** One uninterrupted sound on a deck. Everything that would be a jump in it, such as a hot cue, is
    another strand that is faded in while this one fades out.

    Inside, a voice that plays like a turntable and is there at once hands over to one that keeps the key
    as soon as that is ready. */
class Strand
{
public:
    Strand (StretcherPool& pool, int deck) : stretch (pool, deck) {}

    /** Follows a plan, and is to be heard from a frame of it on. Silent until begin(). */
    void startPlanned (const DeckTools&, Sound, PlannedCourse, double heardFrom, double framesUntilHeard, bool needsStretch);
    /** Follows the hands: a motion that somebody else advances. */
    void startLive (const DeckTools&, Sound, const Motion&, bool needsStretch);
    /** The same place with another sound. Begins when it is ready, and then `before` leaves. */
    void startInPlaceOf (Strand& before, const DeckTools&, Sound, float fadeFrames, bool needsStretch);

    void begin (float fadeFrames, int wait = 0, Fade::Shape = Fade::Shape::equalPower);
    void beginWhenReady (Strand* before, float fadeFrames);
    /** Between two quanta, so that both fades start on the same frame. */
    void takeOverIfReady();
    void leave (float fadeFrames, int wait = 0, Fade::Shape = Fade::Shape::equalPower);
    void drop();

    /** The motion that it follows does something else now. This goes on as it was before. */
    void detach (const Motion& asBefore);
    /** From a plan to the hands, at the same place. */
    void attach (const Motion& m, ParcelRef gridKeeper) { course = &m; isPlanned = false; playing.gridKeeper = std::move (gridKeeper); }

    bool isIdle() const                                 { return course == nullptr; }
    bool isWaiting() const                              { return ! isIdle() && ! hasBegun; }
    bool isLeaving() const                              { return ! isIdle() && hasBegun && gain.isLeaving(); }
    bool isSounding() const                             { return ! isIdle() && hasBegun && ! gain.isLeaving(); }
    bool isStarved() const                              { return ! isIdle() && resident.isLeaving(); }
    bool followsPlan() const                            { return ! isIdle() && isPlanned; }
    bool followsHands() const                           { return ! isIdle() && ! isPlanned && course != &own; }
    bool beginsByItself() const                         { return startsWhenReady; }
    bool isStretching() const                           { return ! keyLocked.isOff(); }
    double heardFrom() const                            { return heardAt; }
    float level() const                                 { return gain.level(); }

    const Sound& sound() const                          { return playing; }
    PlannedCourse& plannedCourse()                      { return planned; }
    const PlannedCourse& plannedCourse() const          { return planned; }
    const Course& currentCourse() const                 { return *course; }

    /** Whether something of the tape from there on is in what it already plays. */
    bool hasRead (double tape) const;

    /** Adds one quantum. */
    void render (DeckTools&, const PitchSetting&, DeckSound&) noexcept;

    /** The position moves on, for one that goes by itself. */
    void advance() noexcept                             { if (course == &own) own.advance(); }

    void setBeatsMoved (double by)                      { if (course == &own) own.setBeatsMoved (by); }

private:
    void reset (const DeckTools&, Sound);
    bool wantsStretch (const PitchSetting&, double rate) const;
    void renderVoices (DeckTools&, const PitchSetting&, const ChannelPointers& out) noexcept;
    void mixVoices (const ChannelPointers& out, int channels) noexcept;

    Sound playing;
    const Course* course = nullptr;
    PlannedCourse planned;
    Motion own;                                         // after detach()

    VinylVoice vinyl;
    StretchVoice stretch;
    Fade gain, keyLocked, resident;                     // of the whole, of the second voice, while in memory
    float voiceLikeness = 0;
    bool hasBegun = false, isPlanned = false;

    double heardAt = 0;                                 // frame of the plan

    Strand* predecessor = nullptr;                      // to be faded out when this is ready
    int predecessorLife = 0, life = 0;                  // counts what this was used for, so that nobody takes one for another
    bool startsWhenReady = false, isReady = false;
    float handoverFrames = 0;
};
}
