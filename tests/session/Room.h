#pragma once

#include "session/Session.h"
#include "session/plan/Merge.h"
#include <catch2/catch_test_macros.hpp>
#include <atomic>
#include <filesystem>
#include <string>

namespace spritz::session::test
{
/** A folder that is gone when the test is over. */
class Folder
{
public:
    Folder();
    ~Folder();
    std::string operator/ (const std::string& name) const;

private:
    std::filesystem::path path;
};

/** A kick on every beat, a bass and a tone, so that silence, a missing beat and a wrong track all show. */
AssetRef groove (double bpm, double seconds, double toneHz, double sampleRate = 44100);

/** A session without threads and without a sound card. Time passes as fast as it can be rendered, and whoever waits
    in it waits in music time. */
class Room
{
public:
    explicit Room (int tracks = 12, int bars = 64);
    ~Room();

    Session& operator*()                        { return *session; }
    Session* operator->()                       { return session.get(); }

    /** Renders, and steps the session fifty times a second. */
    void play (double seconds);
    /** Until something is so, or so many seconds have passed. */
    bool playUntil (const std::function<bool()>&, double maxSeconds);

    EditResult edit (const std::string& script, Actor by = {}, bool shift = true);
    std::string failedEdit (EditRequest);
    std::vector<LogEntry> log (LogEntry::Kind) const;
    /** What went wrong, but not that this computer was busy, which says nothing about the program. */
    std::string problems() const;
    double now() const                          { return seconds; }

    /** The program is killed: nothing is said, saved or closed. */
    void crash();
    void restart();

    std::shared_ptr<Session> session;
    std::atomic<bool> cantLoad { false };
    Options options;

    double longestSilence = 0;                  // seconds of the master, since the first sound
    float peak = 0;
    bool keepsSound = false;
    std::vector<float> sound;                   // left, if it is kept

private:
    Folder folder;
    double seconds = 0, silence = 0;
    bool hasBegun = false;
    int trackBars = 64;

    void open (int tracks);
};
}
