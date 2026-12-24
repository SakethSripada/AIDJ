#pragma once

#include "control/Host.h"

namespace aidj::control
{
/** The session as the tools see it. */
class SessionHost final : public Host
{
public:
    explicit SessionHost (std::shared_ptr<session::Session> s) : session (std::move (s)) {}

    std::shared_ptr<const session::State> state() const override    { return session->state(); }
    engine::Snapshot snapshot() const override                      { return session->engine().snapshot(); }
    double sampleRate() const override                              { return session->engine().config().sampleRate; }
    Fence fence() const override                                    { return session->fence(); }
    double runwaySeconds() const override                           { return session->runwaySeconds(); }
    std::int64_t now() const override;
    const TrackSource& tracks() const override                      { return session->library(); }
    library::Matches search (const library::Query& q) const override                { return session->library().search (q); }
    std::vector<session::LogEntry> eventsSince (std::uint64_t n) const override     { return session->events (n); }

    std::uint64_t connect (std::string name, std::string client, session::Permission p) override { return session->connect (std::move (name), std::move (client), p); }
    void disconnect (std::uint64_t c) override                      { session->disconnect (c); }
    session::Actor actor (std::uint64_t c) const override           { return session->actor (c); }
    void noteActivity (std::uint64_t c, std::string doing, bool isWaiting) override { session->noteActivity (c, std::move (doing), isWaiting); }
    Status takeBooth (std::uint64_t c) override                     { return session->takeBooth (c); }
    Status leaveBooth (std::uint64_t c) override                    { return session->leaveBooth (c); }

    Result<session::EditResult> edit (const session::EditRequest& r) override       { return session->edit (r); }
    Status undo (const session::Actor& a) override                  { return session->undo (a); }
    Status redo (const session::Actor& a) override                  { return session->redo (a); }
    Status accept (int p, const session::Actor& a) override         { return session->accept (p, a); }
    Status reject (int p, const session::Actor& a) override         { return session->reject (p, a); }
    Status start (const session::Actor& a) override                 { return session->start (a); }
    Status stop (const session::Actor& a) override                  { return session->stop (a); }
    Status pause (bool on, const session::Actor& a) override        { return session->pause (on, a); }
    Status record (bool on, const session::Actor& a) override       { return session->record (on, a); }
    Status skipToNext (const session::Actor& a, const std::string& style) override  { return session->skipToNext (a, style); }
    Status keepPlaying (int bars, const session::Actor& a) override { return session->keepPlaying (bars, a); }
    void setGoal (std::string t) override                           { session->setGoal (std::move (t)); }
    void setNotes (std::string t) override                          { session->setNotes (std::move (t)); }
    void say (const session::Actor& a, std::string t) override      { session->say (a, std::move (t)); }
    Status answerRequest (int id, std::string t) override           { return session->answerRequest (id, std::move (t)); }

    int import (std::string folder, const session::Actor& a) override               { return session->import ({ std::move (folder) }, a); }
    int analyze (std::vector<TrackId> t, const session::Actor& a) override          { return session->analyze (std::move (t), a); }
    int separate (std::vector<TrackId> t, const session::Actor& a) override         { return session->separate (std::move (t), a); }
    int exportSet (std::string file, const session::Actor& a) override              { return session->exportSet (std::move (file), a); }
    void cancelJob (int id) override                                { session->cancelJob (id); }

    Result<critic::Audition> audition (critic::Spot spot, const std::string& script, const KeepGoing& k) override { return session->audition (spot, script, false, k); }
    Result<std::vector<session::Session::Suggestion>> suggest (int item, TrackId to, const std::string& wish, int count, const KeepGoing& k) override
    {
        return session->suggest (item, to, wish, count, k);
    }

    std::function<void()> listen (std::function<void()>) override;

private:
    std::shared_ptr<session::Session> session;
};
}
