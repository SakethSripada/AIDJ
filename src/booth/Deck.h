#pragma once

#include "booth/DeckNow.h"
#include "booth/Desk.h"
#include "booth/Loading.h"

namespace spritz::booth
{
/** The rules of the buttons of one deck, as they are written down in docs/decks.md. Each group of them has a file
    of its own: Transport, Cues, Loops, Sync, Platter and Loading. Times are seconds of the track, and beats those of
    the grid that the engine has for it. */
class Deck
{
public:
    Deck (Desk&, int index);

    /** Call before anything else, after the link has got a new snapshot. */
    void refresh();
    void tick();

    bool press (Button, int argument, Hand);
    void release (Button, int argument, Hand);
    void releaseAll();

    bool take (Hand);
    void giveBack();
    /** Whether somebody may play the deck. If not, there is a notice. */
    bool mayPlay (Hand);

    bool seek (double seconds, Hand);
    bool nudge (double beats, Hand);
    bool setLoop (double startBeat, double beats, Hand);
    bool setTempo (double rate, Hand);
    void setTempoRange (float);
    void scratch (float rate, Hand);
    void endScratch();

    /** The request with its number, if the deck may be loaded. */
    std::optional<LoadRequest> beginLoading (LoadRequest);
    void finishLoading (const LoadRequest&, const Loaded&);
    void eject (Hand);
    void updateTrack (const TrackRef&);
    void replaceSound (const AssetRef&);
    void undoCueEdit();
    /** What to load for it to come back after it was ejected. */
    std::optional<LoadRequest> lastRequest() const      { return ejected; }

    DeckStatus status() const;

    // For the other decks ---------------------------------------------------------------------
    const int index;
    const DeckNow& state() const                        { return *now; }
    const TrackRef& currentTrack() const                { return track; }
    const AssetRef& sound() const                       { return asset; }
    bool hasGrid() const                                { return grid.isValid(); }
    bool isPreviewing() const                           { return previewing; }
    bool isAudible() const;                             // its faders let something through
    /** At which it plays, or would play: without bends and scratches. */
    double tempo() const;
    double heardFor() const                             { return audibleSince < 0 ? 0 : desk.seconds - audibleSince; }
    void showAsSource (bool b)                          { givesTempo = b; }
    void say (std::string text)                         { notice = std::move (text); }

    /** The beats and the tempo of the set become those of this deck. */
    void leadSet();

private:
    // Transport.cpp
    bool pressPlay();
    void startPlaying();
    void stop (double brakeSeconds = 0, double spinRate = 0);
    void pressBrake (int milliseconds, bool spins);
    void jumpExactly (double seconds);
    bool jumpInPhase (double seconds);
    bool jumpAsQuantizeSays (double seconds);
    bool jumpBy (double beats);
    bool isAtEnd() const;
    /** Ends what is only held for a while, such as rolls, so that something else can begin. */
    void settle();
    void startSlip();
    void armSlip();                                     // if the button is on
    void dropSlip();
    void endPauseInSlip();

    // Cues.cpp
    bool pressCue (Hold&);
    bool pressHotCue (Hold&);
    bool pressSavedLoop (Hold&, const Cue&);
    bool storeHotCue (int slot);
    bool clearHotCue (int slot);
    void storeMainCue (double seconds);
    void goToCue();
    void preview (Hold&, double seconds);
    void latchPreview();
    void endPreview();
    void endPreviewedLoop();
    const Cue* findCue (int slot) const;
    void editCues (const std::function<void (std::vector<Cue>&)>&, bool canBeUndone = true);

    // Loops.cpp
    bool pressLoop (int argument);
    bool pressReloop();
    bool resizeLoop (int by, Hand);
    bool pressLoopIn (Hold&);
    bool pressLoopOut (Hold&);
    void finishLoopIn();
    void finishLoopOut();
    bool moveLoop (double beats, Hand);
    bool pressRoll (Hold&);
    void endRoll();
    bool loopOn (double startBeat, double beats);
    void loopOff();
    bool fits (double startBeat, double beats);
    double loopStartFor (double beats) const;
    std::optional<double> beatsFor (int argument) const;
    void repeatEnd();

    // Sync.cpp
    bool pressSync (int argument, Hand);
    void syncNow (DeckStatus::Sync);
    void setSync (bool follow, bool lock);
    void restoreLock();
    double ratioFor (double bpm) const;
    double ownBpm() const                               { return grid.bpm(); }
    /** The deck that a new one has to fit to, when there is no plan: audible, and best one that follows the set. */
    Deck* reference() const;
    /** Before this deck begins to sound: agrees with the others on the tempo of the set. True if there is something
        to be in phase with. */
    bool agreeOnTempo();
    void bendAsHeld();

    // Platter.cpp
    void pressReverse (Hold&);
    void endReverse();
    void letGoOfPlatter();

    // Loading.cpp
    /** Why nothing may be loaded now, or an empty text. */
    std::string protection() const;
    void put (const LoadRequest&, const Loaded&);
    void continueLike (Deck& other);
    void applyNewGrid();
    void sendToEngine();
    void adopt (const TrackRef&);
    double usualStart() const;
    void forgetHolds();

    // Deck.cpp
    bool act (Hold&, bool isFirst);
    void end (Hold&);
    Hold* findHold (Button, int argument, Hand);
    bool isHeld (Hold::Release) const;
    bool refuse (std::string why)                       { say (std::move (why)); return false; }

    double beatAt (double seconds) const                { return grid.beatAt (seconds); }
    double secondsAt (double beat) const                { return grid.secondsAt (beat); }
    double length() const;                              // seconds
    double heard() const;                               // where the track is heard to be right now
    double snapped (double seconds) const;              // where quantize puts a cue
    bool quantizes() const                              { return quantize && canQuantize(); }
    bool canQuantize() const;

    Desk& desk;
    DeckWatch now;

    TrackRef track;
    std::uint64_t trackInEngine = 0;
    AssetRef asset;                                     // null if the plan brought it
    BeatGrid grid;                                      // that the engine has for the track
    SoundEnds ends;
    std::vector<std::vector<Cue>> undoneCues;
    std::vector<Hold> holds;

    double cueSeconds = 0, returnSeconds = 0;
    bool previewing = false, previewsLoop = false;

    struct Loop { bool hasIn = false, hasOut = false; double in = 0, out = 0; } loop;
    int loopPower = 2;

    DeckStatus::Sync wanted = DeckStatus::Sync::beat;
    double ratio = 1, ownRate = 1;
    bool isFresh = false;                               // nothing has given the track a tempo yet
    double bend = 0, lastOffset = 0;

    bool quantize = true, wantsSlip = false, keyLock = true;
    double loopUnderSlip = 0, loopStartUnderSlip = 0;   // the track goes on in this loop, beats 0: in none
    bool isPausedInSlip = false;                        // the track goes on underneath a deck that stands
    bool isReversing = false, playsAfterPlatter = false, wasMoving = false;
    float tempoRange = 0.08f;

    Hand takenBy = Hand::agent;
    bool givesTempo = false, repeatsItsEnd = false, needsNewGrid = false;
    double audibleSince = -1;

    std::uint32_t lastLoad = 0;                         // counts the requests; an older one that arrives is ignored
    bool isLoading = false;
    std::optional<LoadRequest> ejected;
    std::string problem, notice;
};
}
