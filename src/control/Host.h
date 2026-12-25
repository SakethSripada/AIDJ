#pragma once

#include "control/script/Changes.h"
#include "session/Session.h"

namespace spritz::control
{
/** What the tools need of the running program, and no more. The session is behind it in the application, and a
    stand-in in tests. Any thread may call it.

    Permissions are checked by the tools before they call, and by the session again. */
class Host
{
public:
    using Fence = session::Session::Fence;
    using KeepGoing = std::function<bool (double)>;

    virtual ~Host() = default;

    // What there is ---------------------------------------------------------------------------------
    virtual std::shared_ptr<const session::State> state() const = 0;
    virtual engine::Snapshot snapshot() const = 0;
    virtual double sampleRate() const = 0;
    virtual Fence fence() const = 0;
    virtual double runwaySeconds() const = 0;
    virtual std::int64_t now() const = 0;                           // Unix milliseconds
    virtual const TrackSource& tracks() const = 0;
    virtual library::Matches search (const library::Query&) const = 0;
    virtual std::vector<session::LogEntry> eventsSince (std::uint64_t) const = 0;

    // Who is there ------------------------------------------------------------------------------------
    virtual std::uint64_t connect (std::string name, std::string client, session::Permission) = 0;
    virtual void disconnect (std::uint64_t) = 0;
    virtual session::Actor actor (std::uint64_t) const = 0;
    virtual void noteActivity (std::uint64_t, std::string doing, bool isWaiting) = 0;
    virtual Status takeBooth (std::uint64_t) = 0;
    virtual Status leaveBooth (std::uint64_t) = 0;

    // The plan and the set ------------------------------------------------------------------------------
    virtual Result<session::EditResult> edit (const session::EditRequest&) = 0;
    virtual Status undo (const session::Actor&) = 0;
    virtual Status redo (const session::Actor&) = 0;
    virtual Status accept (int proposal, const session::Actor&) = 0;
    virtual Status reject (int proposal, const session::Actor&) = 0;
    virtual Status start (const session::Actor&) = 0;
    virtual Status stop (const session::Actor&) = 0;
    virtual Status pause (bool, const session::Actor&) = 0;
    virtual Status record (bool, const session::Actor&) = 0;
    virtual Status skipToNext (const session::Actor&, const std::string& style) = 0;
    virtual Status keepPlaying (int bars, const session::Actor&) = 0;
    virtual void setGoal (std::string) = 0;
    virtual void setNotes (std::string) = 0;
    virtual void say (const session::Actor&, std::string) = 0;
    virtual Status answerRequest (int, std::string) = 0;

    // Slow things ---------------------------------------------------------------------------------------
    virtual int import (std::string folder, const session::Actor&) = 0;
    virtual int analyze (std::vector<TrackId>, const session::Actor&) = 0;
    virtual int separate (std::vector<TrackId>, const session::Actor&) = 0;
    virtual int exportSet (std::string file, const session::Actor&) = 0;
    virtual void cancelJob (int) = 0;

    virtual Result<critic::Audition> audition (critic::Spot spot, const std::string& script, const KeepGoing&) = 0;
    virtual Result<std::vector<session::Session::Suggestion>> suggest (int item, TrackId to, const std::string& wish, int count, const KeepGoing&) = 0;

    /** Called after something has changed, from any thread and until the returned function is called. */
    virtual std::function<void()> listen (std::function<void()>) = 0;
};
}
