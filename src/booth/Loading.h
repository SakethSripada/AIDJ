#pragma once

#include "booth/Booth.h"
#include <mutex>
#include <vector>

namespace spritz::booth
{
struct LoadRequest
{
    TrackRef track;
    Hand hand = Hand::person;
    bool evenIfPlaying = false;
    std::optional<double> startSeconds;         // otherwise at the cue
    int doubleOf = -1;                          // the deck to go on like
    std::uint32_t number = 0;
};

/** Where the sound of a recording begins, and what can be repeated when it is over. */
struct SoundEnds
{
    double firstSound = 0;                      // seconds
    double tailBeat = 0;                        // the first of the last four beats that have energy
    bool hasTail = false;
};

SoundEnds endsOf (const PcmAsset&, const BeatGrid&, double sampleRate);

/** The grid to play a track by: its own, or as long as it hasn't been analyzed the one from another program. */
const BeatGrid& gridOf (const Track&);

struct Loaded
{
    AssetRef asset;                             // null if it failed
    std::string problem;
    SoundEnds ends;
};

/** Where loaders put what they have loaded, from any thread, also after the booth is gone. */
class Mailbox
{
public:
    struct Letter { int deck = 0; LoadRequest request; Loaded loaded; };

    void put (Letter);
    std::vector<Letter> takeAll();

private:
    std::mutex lock;
    std::vector<Letter> letters;
};
}
