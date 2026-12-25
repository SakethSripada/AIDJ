#pragma once

#include "analysis/Analyzer.h"
#include "booth/Booth.h"
#include "engine/Telemetry.h"
#include "library/Library.h"
#include "session/Session.h"
#include <functional>
#include <juce_graphics/juce_graphics.h>
#include <memory>
#include <string>
#include <vector>

namespace spritz::ui
{
/** Everything that the window sees and does goes through here. LiveSource is the running session;
    DemoSource makes it all up, for pictures, tests and work on the window without any music.

    For the message thread only. Nothing here may wait: what takes time answers later, on the message
    thread, and until then a view shows that it isn't there yet. */
class Source
{
public:
    virtual ~Source() = default;

    /** Once at the start of each frame, before anything is drawn. */
    virtual void advance (double seconds) = 0;

    // What there is -------------------------------------------------------------------------------

    /** The engine as it is heard at the moment this frame is seen, not as it was last reported. */
    virtual const engine::Snapshot& snapshot() const = 0;
    virtual std::shared_ptr<const session::State> state() const = 0;
    virtual const booth::DeckStatus& deck (int) const = 0;

    struct AudioStatus
    {
        double sampleRate = 0, latencyMs = 0;   // sampleRate 0: no device is open
        int blockSize = 0;
        bool hasHeadphones = false;             // a cue output of its own
    };
    virtual AudioStatus audio() const = 0;

    virtual TrackRef track (TrackId) const = 0;
    /** Null until it has been read. Asking begins that. */
    virtual std::shared_ptr<const analysis::Waveform> waveform (TrackId) = 0;
    /** A square picture, or null while there is none. */
    virtual juce::Image artwork (TrackId) = 0;

    // The booth, by a person's hand -----------------------------------------------------------------
    virtual void press (int deck, booth::Button, int argument = 0) = 0;
    virtual void release (int deck, booth::Button, int argument = 0) = 0;
    virtual booth::Booth::LoadResult load (int deck, TrackId, bool evenIfPlaying = false) = 0;
    virtual void eject (int deck) = 0;                          // an empty deck gets its last track back
    virtual void copyDeck (int from, int to) = 0;               // instant doubles
    virtual void set (engine::ParamId, float value) = 0;
    virtual void letGo (engine::ParamId) = 0;
    virtual void letGoOfAll() = 0;
    virtual void setFilter (int deck, float position) = 0;
    virtual float filter (int deck) const = 0;
    virtual void setTempo (int deck, double rate) = 0;
    virtual void setTempoRange (int deck, float range) = 0;
    virtual void seek (int deck, double seconds) = 0;
    virtual void nudge (int deck, double beats) = 0;            // of the track, against the set
    virtual void scratch (int deck, float rate) = 0;
    virtual void endScratch (int deck) = 0;
    virtual void setLoop (int deck, double startBeat, double beats) = 0;
    virtual void giveBackDeck (int deck) = 0;

    // The set and its agents ---------------------------------------------------------------------------
    /** Plays the plan, or what the autopilot chooses if there is none. */
    virtual void startSet() = 0;
    virtual void pauseSet (bool) = 0;
    virtual void endSet() = 0;
    virtual void takeOver() = 0;
    virtual void giveBack() = 0;
    virtual void keepPlaying (int bars) = 0;
    virtual void skipToNext() = 0;
    virtual void setAutopilot (bool) = 0;
    virtual void record (bool) = 0;
    virtual void undo() = 0;
    /** What the person wants, for agents to read. */
    virtual void request (const std::string&) = 0;
    virtual void answerProposal (int id, bool shouldAccept) = 0;
    /** A change of the plan by the person. The answer is empty if it was done, or says why not. */
    virtual void edit (const std::string& script, const std::string& label, std::function<void (std::string problem)>) = 0;

    // The library --------------------------------------------------------------------------------------

    /** Goes up with every change of tracks or crates. */
    virtual int libraryVersion() const = 0;
    virtual bool hasMusic() const = 0;
    virtual void search (const library::Query&, std::function<void (library::Matches)>) = 0;
    virtual std::vector<library::Crate> crates() const = 0;
    virtual void createCrate (const library::Crate&, std::function<void (library::CrateId)>) = 0;
    virtual void updateCrate (const library::Crate&) = 0;
    virtual void removeCrate (library::CrateId) = 0;
    virtual void addToCrate (library::CrateId, const std::vector<TrackId>&, int position = -1) = 0;
    virtual void removeFromCrate (library::CrateId, const std::vector<int>& positions) = 0;
    /** Rows of a crate to before another row, both counted before the move. */
    virtual void moveInCrate (library::CrateId, const std::vector<int>& positions, int to) = 0;
    virtual void updateTrack (const Track&) = 0;
    /** A grid that a person made. Decks that have the track go on with it. */
    virtual void setGrid (TrackId, const BeatGrid&) = 0;
    /** Takes back the last change of tracks or crates. The answer names it, and is empty if there was none. */
    virtual void undoInLibrary (std::function<void (std::string what)>) = 0;
    virtual void removeTracks (const std::vector<TrackId>&) = 0;
    virtual void analyze (const std::vector<TrackId>&) = 0;
    virtual void separate (const std::vector<TrackId>&) = 0;
    virtual void import (const std::vector<std::string>& paths) = 0;

    // Files for other programs and people. The answer is empty if it was done, or says why not.
    using Done = std::function<void (std::string problem)>;
    virtual void exportTracks (const std::vector<TrackId>&, const std::string& file, Done) = 0;
    /** What was played in the last set, with its times, or as a playlist if the name ends in .m3u8. */
    virtual void exportHistory (const std::string& file, Done) = 0;
    /** The planned set as sound. Goes on in the background, faster than it plays. */
    virtual void exportSet (const std::string& file, Done) = 0;

    /** Plays a track in the headphones from a place, 0 to 1, next to everything else. */
    virtual void preview (TrackId, double from) = 0;
    virtual void stopPreview() = 0;
    struct Preview { TrackId track = 0; double at = 0; };
    virtual Preview previewed() const = 0;

    // The sampler --------------------------------------------------------------------------------------
    virtual const session::SamplePads::List& samples() const = 0;
    virtual std::vector<std::string> sampleNames() const = 0;   // of the sounds that come with the program
    virtual void pressSample (int slot) = 0;
    virtual void releaseSample (int slot) = 0;
    virtual void stopSamples() = 0;
    virtual void putSample (int slot, const session::SamplePad&) = 0;
    virtual void resetSamples() = 0;
    /** Makes a sample of the loop of a deck, or of what it has just played. */
    virtual void catchLoop (int deck, int slot) = 0;
};
}
