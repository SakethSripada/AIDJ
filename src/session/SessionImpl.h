#pragma once

#include "autopilot/Autopilot.h"
#include "control/script/ScriptEdit.h"
#include "session/Session.h"
#include "session/plan/History.h"
#include "session/set/PlayedTracks.h"
#include "session/set/Stage.h"
#include "session/work/EventLog.h"
#include "session/work/Journal.h"
#include "session/work/SampleBank.h"
#include "session/work/SamplePads.h"
#include "session/work/Sounds.h"
#include <atomic>
#include <set>

namespace spritz::session
{
/** What a job is given. */
struct JobControl
{
    std::atomic<float> progress { 0 };
    std::atomic<bool> isCanceled { false };
};

/** One mutex guards everything that changes. Whoever changes something does it with a Change in hand, which makes
    the new State when it ends. The engine, the sounds and the events have locks of their own, which are only taken
    after this one. The booth and the library call back while they hold theirs, so what they say goes to the inbox
    and is dealt with in step(). */
struct Session::Impl
{
    Impl (Options, std::shared_ptr<library::Library>);
    ~Impl();

    using Kind = LogEntry::Kind;

    //==============================================================================
    // Never exchanged. The order matters: what is further down uses what is further up.
    const Options options;
    const std::function<std::int64_t()> clock;              // Unix milliseconds
    const std::shared_ptr<library::Library> library;
    const analysis::Models models;
    analysis::Cache cache;
    SampleBank samples;
    EventLog events;
    engine::Engine engine;
    AudioLoop audio;
    Workers loaders, thinker, workers;
    SamplePads pads;
    Sounds sounds;
    Stage stage;
    std::unique_ptr<booth::Booth> booth;
    Journal journal;

    std::atomic<bool> isClosing { false };
    int libraryListener = 0;

    //==============================================================================
    // The published picture (Editing.cpp)
    mutable std::mutex publishedMutex;
    std::shared_ptr<const State> published;

    mutable std::recursive_mutex mutex;
    State now;                                              // what will be published next
    History history;
    bool isDirty = false;                                   // `now` differs from what is published
    int nesting = 0;

    class Change
    {
    public:
        explicit Change (Impl&);
        ~Change();

    private:
        Impl& impl;
        std::unique_lock<std::recursive_mutex> lock;
    };

    template <class T> void keep (T State::* field, T value);     // changes one of the few things that are written down as they are
    void touch()                                            { isDirty = true; }
    std::uint64_t log (Kind, std::string who, std::string text);
    std::shared_ptr<const State> state() const;

    // Things that other threads want done on this one -------------------------------------------
    std::mutex inboxMutex;
    std::vector<std::function<void()>> inbox;
    void later (std::function<void()>);
    void emptyInbox();

    std::mutex listenerMutex;
    std::condition_variable listenerIsDone;
    std::map<int, std::function<void()>> listeners;
    int lastListener = 0, calling = 0;
    std::thread::id callingThread;
    std::atomic<bool> hasNews { false };
    void tellListeners();

    // The plan (Editing.cpp, Undo.cpp) --------------------------------------------------------------
    struct Wanted { std::string script, author, why, reader; std::optional<int> base; bool shiftIfLate = false; };
    Result<control::EditedPlan> evaluate (const Wanted&, double laterSeconds = 0) const;
    Result<EditResult> edit (const EditRequest&);
    /** Takes over a new plan: works it out, sends it to the engine and writes it down. */
    Status commit (plan::SetPlan, Revision, std::vector<std::string>* notices = nullptr, bool isRedo = false);
    /** What follows from a new plan, however it came about. */
    void adopt (plan::SetPlan, const plan::Compiled&, Revision, bool isRedo = false);
    Status checkLoading (const plan::SetPlan&) const;
    void renewProposals();
    void forgetReports (const plan::SetPlan& before, const plan::SetPlan& after);
    Status accept (int proposal, const Actor&);
    Status reject (int proposal, const Actor&);
    Status undo (const Actor&);
    Status redo (const Actor&);
    Status takeBack (const History::Entry&, bool again, const Actor&);
    int lastProposal = 0;

    // Playing (Conducting.cpp, Handover.cpp) --------------------------------------------------------
    Status start (const Actor&);
    Status stop (const Actor&);
    Status pause (bool, const Actor&);
    Status skipToNext (const Actor&, std::string_view style);
    Status keepPlaying (int bars, const Actor&);
    Status record (bool, const Actor&);
    std::string recordingFolder;                            // instead of the one in the options
    bool recordsFlac = false;
    void takeOver();
    void giveBack();

    bool launchIsDue = false;                               // as soon as the first sound is loaded
    std::string setName;
    void tryLaunch();
    void restore();

    struct Handover { int deck = 0; Frame at = 0; };
    bool joinIsDue = false;                                 // the plan is to go on from what hands play
    std::optional<Handover> handover;                       // agreed; the plan goes on at that frame
    Status tryJoin();
    void finishHandover();
    std::optional<int> audibleDeck() const;                 // the loudest that a person plays

    /** The item that is heard at the fence or, if two are, the one that leads there. */
    const plan::Timeline::Place* placeAt (Frame) const;
    double barAtFence (const plan::Timeline::Place&) const;     // of its track

    // step() (Watching.cpp) ---------------------------------------------------------------------------
    std::thread thread;
    void run();
    void step();
    void readEngineEvents();
    void followTheSet();
    void wantSounds();
    void rescueWhatIsntLoaded();
    void replay();                                          // the same plan once more, with what has been loaded since
    void noteTakenDecks();
    void notePlayed (std::vector<library::Played>);
    void notePosition();
    bool isEvery (double seconds, std::int64_t& last) const;    // true once in so many seconds
    double secondsUntil (Frame) const;

    std::set<int> begun;                                    // items and mixes that have been announced
    bool mustReplay = false;
    std::vector<TrackId> notLoaded;
    std::uint32_t takenDecks = 0;
    std::map<std::string, std::int64_t> toldAt;             // problems, so that none is told again and again
    void complain (const std::string& key, std::string text);
    PlayedTracks played;
    std::int64_t lastPosition = 0, lastWanted = 0, lastWatch = 0, lastPeople = 0, lastJobs = 0;

    // The autopilot (Autoplay.cpp) -----------------------------------------------------------------
    std::unique_ptr<autopilot::Autopilot> autopilot;
    bool isThinking = false, toldRunway = false;
    void watchRunway();
    void think (double seconds);
    void append (const autopilot::Step&, int lastItem);
    void stretch (double bars, const std::string& why);
    autopilot::Wish wish() const;
    critic::Sources sources();

    // Listening ahead (Listening.cpp) ------------------------------------------------------------
    std::atomic<int> auditions { 0 };
    bool isListening = false;
    void listenAhead();
    Result<critic::Audition> audition (critic::Spot spot, const std::string& script, bool keepAudio, const std::function<bool (double)>&);
    Result<std::vector<Suggestion>> suggest (int from, TrackId to, const std::string& wish, int count, const std::function<bool (double)>&);

    // Jobs (Jobs.cpp, Work.cpp) -----------------------------------------------------------------------
    std::map<int, std::shared_ptr<JobControl>> controls;
    int lastJob = 0;

    using Work = std::function<Status (JobControl&)>;
    int startJob (std::string what, Work);
    int failedJob (std::string what, std::string problem);
    /** The same for many things, some at a time. Problems of single ones are counted and don't stop the others. */
    int startJob (std::string what, std::vector<TrackId>, std::function<Status (const Track&, const std::function<bool (double)>&)>);
    void endJob (int, Status);
    void watchJobs();
    void giveWay (const JobControl&) const;                 // while audio needs the processor
    Status mayTouch (const std::string& path, const Actor&) const;

    Status analyzeTrack (const Track&, const std::function<bool (double)>&);
    Status separateTrack (const Track&, const std::function<bool (double)>&);
    Result<AssetRef> loadTrack (const Track&) const;
    int import (std::vector<std::string>, const Actor&);
    int exportSet (std::string file, const Actor&);
    Status catchLoop (int deck, int slot);                  // Catching.cpp

    // People (People.cpp) ----------------------------------------------------------------------------
    std::uint64_t lastConnection = 0;
    AgentInfo* agent (std::uint64_t);
    Actor actor (std::uint64_t) const;
};

/** An error, unless they may do that. */
Status mustBe (const Actor&, Permission, const char* what);
std::string trackName (const TrackSource&, TrackId);        // "Rooms" by Mira Voss
}
