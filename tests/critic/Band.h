#pragma once

#include "critic/Critic.h"
#include <map>
#include <string>

/** A small band that plays club music to order, so that tests need no files and know everything. */
namespace spritz::critic::test
{
struct Song
{
    std::string name = "a";
    double bpm = 120;                           // 120, 125 and 126 have whole numbers of frames in a bar
    int root = 9;                               // of the chords, 0 is C; always minor
    std::vector<BeatSpan> vocals {};
    bool hasStems = true;
    double gridError = 0;                       // seconds that the analysis is late by
    int downbeatError = 0;                      // beats
    float loudness = 0;                         // dB more than the analysis says
    double silenceBefore = 0.25;                // seconds before the first beat
};

/** Every song has the same form: 8 bars of drums, 16 of everything, 8 without drums and bass, 16 of everything, 8 of drums. */
class Band : public TrackSource
{
public:
    static constexpr int bars = 56;

    explicit Band (const std::vector<Song>&);

    TrackRef find (TrackId) const override;
    TrackId id (const std::string& name) const              { return ids.at (name); }
    Sources sources() const;

    mutable int asked = 0;                      // how often a sound was asked for

private:
    struct Entry { TrackRef track; AssetRef sound; };
    std::map<std::string, TrackId> ids;
    std::vector<Entry> entries;
};
}
