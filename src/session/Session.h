#pragma once

#include "analysis/Analyzer.h"
#include "base/Result.h"
#include "booth/Booth.h"
#include "critic/Critic.h"
#include "library/Library.h"
#include "plan/Compile.h"
#include "session/AudioLoop.h"
#include "session/work/SamplePads.h"
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

/** Everything that runs while music plays, apart from the window: the engine, the library, the plan with its
    history, the autopilot and whoever is connected. The interface and the agent tools are two views of it. */
namespace spritz::session
{
enum class Permission : std::uint8_t { observe, suggest, perform, full };

/** Whoever does something: "you", "autopilot", or the name an agent gave. */
struct Actor
{
    std::string name = "you";
    Permission permission = Permission::full;
    bool isPerson = true;
    std::uint64_t connection = 0;
};

struct Revision
{
    int number = 0;
    std::string author, label, why, script;
    std::int64_t at = 0;                        // Unix milliseconds
    int undoes = 0;                             // the revision that this one takes back
};

struct Proposal
{
    int id = 0;                                 // p3
    std::string author, label, why, script;
    int basedOn = 0;
    std::shared_ptr<const plan::SetPlan> result;            // the plan if it were accepted now
    std::shared_ptr<const plan::Timeline> timeline;
};

struct AgentInfo
{
    std::uint64_t connection = 0;
    std::string name, client;                   // name: what it calls itself; client: the program
    Permission permission = Permission::observe;
    bool isWaiting = false, hasBooth = false;   // hasBooth: the one agent that may act live
    std::string doing;                          // the last thing it did, in a few words
    std::int64_t lastSeenAt = 0;
};

struct Request { int id = 0; std::string text; int people = 1; std::int64_t at = 0; std::string answer; };

struct Job { int id = 0; std::string what; float progress = 0; bool isDone = false; std::string problem; };

struct LogEntry
{
    std::uint64_t number = 0;                   // e121
    std::int64_t at = 0;
    enum class Kind : std::uint8_t { mixBegan, itemBegan, edited, taken, givenBack, request, problem, proposal, job, said, setBegan, setEnded, agentJoined, agentLeft, autopilot, runwayShort } kind {};
    std::string who, text;
};

enum class Mode : std::uint8_t
{
    idle,                                       // no set is running; decks can be played by hand
    playing,
    paused,
    handsOn                                     // a person has taken over everything; the plan waits
};

/** A consistent picture of all that changes slowly. Never changes once it is made. */
struct State
{
    int revision = 0;
    Mode mode = Mode::idle;
    std::shared_ptr<const plan::SetPlan> plan;
    std::shared_ptr<const plan::Timeline> timeline;
    std::vector<Revision> history;              // newest last
    std::vector<Proposal> proposals;
    std::vector<AgentInfo> agents;
    std::vector<Request> requests;
    std::vector<LogEntry> sayings;              // the last few things that agents told the person
    std::vector<Job> jobs;
    std::map<int, critic::Report> reports;      // by mix, as far as they have been listened to
    std::string goal, notes, houseRules;        // notes: from one agent for the next; houseRules: the person's
    bool autopilotIsOn = true, autopilotIsPlaying = false;
    bool isRecording = false;
    std::string recordingFile;
    double giveBackBeat = -1;                   // when the plan goes on after a takeover; -1: not agreed
    std::uint64_t lastEvent = 0;
    std::vector<std::string> openFolders;       // where agents may import from and export to
};

struct EditRequest
{
    std::string script, label, why;
    Actor by;
    std::optional<int> base;                    // fails if somebody else has changed the same things since
    enum class How : std::uint8_t { apply, check, propose } how = How::apply;
    bool shiftIfLate = false;
};

struct EditResult
{
    int revision = 0, proposal = 0;             // one of them, or neither after a check
    std::vector<std::string> changes, notices;
};

struct Options
{
    std::string libraryFile, cacheFolder, sampleFolder, recordingFolder, modelFolder;
    engine::Config engine {};
    bool startsThreads = true;                  // false in tests, which call step() themselves

    /** For tests: where the sound of a track comes from, if not from its file, and what time it is, in Unix
        milliseconds. */
    std::function<Result<AssetRef> (const Track&)> loadSound {};
    std::function<std::int64_t()> clock {};
};

class Session
{
public:
    static Result<std::shared_ptr<Session>> create (Options);
    ~Session();

    engine::Engine& engine();
    booth::Booth& booth();
    library::Library& library();
    AudioLoop& audio();
    SamplePads& pads();
    std::vector<std::string> sampleNames() const;           // that come with the program
    /** Puts the loop of a deck on a pad of the sampler, or what it has just played, as it sounds: without the stems
        that are muted. Writes a file, so not from a thread that may not wait. */
    Status catchLoop (int deck, int slot);
    analysis::Cache& cache();                   // waveforms, artwork, stems
    const Options& options() const;

    std::shared_ptr<const State> state() const;             // cheap, any thread

    // The plan. Any thread but the audio thread. -------------------------------------------------
    Result<EditResult> edit (const EditRequest&);
    Status undo (const Actor&);
    Status redo (const Actor&);
    Status accept (int proposal, const Actor&);
    Status reject (int proposal, const Actor&);

    /** Nothing before this can be changed any more, in frames and in beats of the set. */
    struct Fence { Frame frame = 0; double beat = 0; };
    Fence fence() const;
    /** What the engine does, at the place in the set where it is. While a set waits to begin, that is its start. */
    engine::Snapshot snapshot() const;
    double runwaySeconds() const;               // how much planned music lies ahead

    // The set ------------------------------------------------------------------------------------
    Status start (const Actor&);
    Status stop (const Actor&);
    Status pause (bool, const Actor&);
    /** A person takes everything; the sound goes on as it is. */
    void takeOver();
    /** The plan goes on at the next phrase. */
    void giveBack();
    Status skipToNext (const Actor&, std::string_view style = {});
    Status keepPlaying (int bars, const Actor&);            // the current track, longer
    void setAutopilot (bool);
    void setGoal (std::string), setNotes (std::string), setHouseRules (std::string);
    void say (const Actor&, std::string);
    int addRequest (std::string);
    Status answerRequest (int, std::string);
    Status record (bool, const Actor&);
    /** Where recordings go from now on, and whether as FLAC and not WAV. */
    void setRecording (std::string folder, bool isFlac);

    // Slow things run as jobs --------------------------------------------------------------------
    int import (std::vector<std::string> paths, const Actor&);
    int analyze (std::vector<TrackId>, const Actor&);
    int separate (std::vector<TrackId>, const Actor&);      // into stems
    int exportSet (std::string file, const Actor&);
    void cancelJob (int);
    void openFolder (std::string);
    void setOpenFolders (std::vector<std::string>);

    /** Renders and judges mixes of the plan, or of other versions of it. Blocks, so call it from a worker. */
    Result<critic::Audition> audition (critic::Spot spot, const std::string& script = {}, bool keepAudio = false,
                                       const std::function<bool (double)>& keepGoing = {});
    /** Tries positions, lengths and styles from an item to a track, or to whatever fits, and returns the best as scripts. */
    struct Suggestion { std::string script, text; float score = 0; };
    Result<std::vector<Suggestion>> suggest (int fromItem, TrackId to, const std::string& wish, int count,
                                             const std::function<bool (double)>& keepGoing = {});

    // Whoever is connected ---------------------------------------------------------------------------
    std::uint64_t connect (std::string name, std::string client, Permission);
    void disconnect (std::uint64_t);
    void setPermission (std::uint64_t, Permission);
    void noteActivity (std::uint64_t, std::string doing, bool isWaiting);
    Actor actor (std::uint64_t) const;
    Status takeBooth (std::uint64_t), leaveBooth (std::uint64_t);

    /** Events after a number, waiting up to a time for the first that `wanted` accepts. */
    std::vector<LogEntry> events (std::uint64_t since, double maxSeconds = 0,
                                  const std::function<bool (const LogEntry&)>& wanted = {},
                                  const std::function<bool()>& keepWaiting = {});

    /** Called on the session's thread after each change. */
    int addListener (std::function<void()>);
    void removeListener (int);

    AssetRef asset (TrackId, bool load);        // load: waits until it is there
    void step();                                // one turn of the session's thread

private:
    struct Impl;
    explicit Session (std::unique_ptr<Impl>);
    std::unique_ptr<Impl> impl;
};
}
