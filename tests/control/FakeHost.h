#pragma once

#include "control/Host.h"
#include "control/script/ScriptEdit.h"
#include <atomic>
#include <map>
#include <mutex>

namespace spritz::control::test
{
/** A track with a known answer for everything. */
struct Sketch
{
    TrackId id = 0;
    std::string title, artist;
    double bpm = 126;
    std::string key = "8A";
    int bars = 129;
    float energy = 7;
    std::vector<BeatSpan> vocals {};            // in bars from 0
    bool isAnalyzed = true, hasStems = true;
};

TrackRef invent (const Sketch&);

/** Behaves as the session does, without sound: revisions and conflicts, proposals, a fence that moves, a booth
    for one, events, jobs. Time stands still until advance() is called. */
class FakeHost final : public Host
{
public:
    /** i7, i8 and i9 with the mixes x7 and x8, a layer l3 and a hit h2, tracks t5 to t812, requests q4 to q6 and a proposal p3. */
    explicit FakeHost (bool isPlaying = true);

    void add (const Sketch&);

    // What a test does to it -----------------------------------------------------------------------
    void advance (double seconds);
    void change (const std::function<void (session::State&)>&);
    void log (session::LogEntry::Kind, std::string who, std::string text);
    /** The person gives everyone who is connected a permission. */
    void allow (session::Permission);
    /** The person edits. */
    session::EditResult editAsPerson (const std::string& script);
    void hold (int deck, engine::ParamId, bool isHeld = true);
    void takeDeck (int deck, bool isTaken = true);

    double auditionSeconds = 0;                 // how long one takes, for progress and cancellation
    std::atomic<int> auditions { 0 };

    // Host --------------------------------------------------------------------------------------------
    std::shared_ptr<const session::State> state() const override;
    engine::Snapshot snapshot() const override;
    double sampleRate() const override                              { return 44100; }
    Fence fence() const override;
    double runwaySeconds() const override;
    std::int64_t now() const override;
    const TrackSource& tracks() const override                      { return shelf; }
    library::Matches search (const library::Query&) const override;
    std::vector<session::LogEntry> eventsSince (std::uint64_t) const override;

    std::uint64_t connect (std::string name, std::string client, session::Permission) override;
    void disconnect (std::uint64_t) override;
    session::Actor actor (std::uint64_t) const override;
    void noteActivity (std::uint64_t, std::string, bool) override;
    Status takeBooth (std::uint64_t) override;
    Status leaveBooth (std::uint64_t) override;

    Result<session::EditResult> edit (const session::EditRequest&) override;
    Status undo (const session::Actor&) override;
    Status redo (const session::Actor&) override;
    Status accept (int, const session::Actor&) override;
    Status reject (int, const session::Actor&) override;
    Status start (const session::Actor&) override;
    Status stop (const session::Actor&) override;
    Status pause (bool, const session::Actor&) override;
    Status record (bool, const session::Actor&) override;
    Status skipToNext (const session::Actor&, const std::string&) override;
    Status keepPlaying (int, const session::Actor&) override;
    void setGoal (std::string) override;
    void setNotes (std::string) override;
    void say (const session::Actor&, std::string) override;
    Status answerRequest (int, std::string) override;

    int import (std::string, const session::Actor&) override;
    int analyze (std::vector<TrackId>, const session::Actor&) override;
    int separate (std::vector<TrackId>, const session::Actor&) override;
    int exportSet (std::string, const session::Actor&) override;
    void cancelJob (int) override;

    Result<critic::Audition> audition (critic::Spot, const std::string&, const KeepGoing&) override;
    Result<std::vector<session::Session::Suggestion>> suggest (int, TrackId, const std::string&, int, const KeepGoing&) override;
    std::function<void()> listen (std::function<void()>) override;

private:
    struct Shelf final : TrackSource
    {
        std::map<TrackId, TrackRef> all;
        TrackRef find (TrackId id) const override { const auto f = all.find (id); return f == all.end() ? nullptr : f->second; }
    };

    mutable std::recursive_mutex mutex;
    Shelf shelf;
    std::shared_ptr<const session::State> current = std::make_shared<session::State>();
    std::vector<session::LogEntry> events;
    std::map<int, std::shared_ptr<const plan::SetPlan>> versions;       // by revision
    std::vector<int> undone;                                            // revisions that redo can bring back
    std::map<int, std::function<void()>> listeners;
    int lastListener = 0, nextProposal = 3, nextJob = 3;
    std::uint64_t lastConnection = 0;
    engine::Snapshot shown;
    double frame = 0;

    Status publish (plan::SetPlan, session::Revision);
    Result<EditedPlan> tryScript (const session::EditRequest&) const;
    int startJob (std::string what);
    void tell();
};
}
