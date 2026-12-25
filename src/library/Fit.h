#pragma once

#include "music/Track.h"
#include <optional>
#include <string>
#include <string_view>

namespace spritz::library
{
/** What is compared of a track. Search has all of it at hand, folded; see folded(). */
struct Side
{
    const Track& track;
    std::string_view title, artist, genre;
    double bpm = 0;                             // 0: not known
    std::optional<Key> key;
};

/** How well one track follows another, part by part: 1 is as good as it gets. Costs little enough to weigh the
    whole library, so the words are made afterwards, for those that are shown. */
struct FitParts
{
    float tempo = 1, key = 1, energy = 1, vocals = 1, character = 1, variety = 1;

    double stretch = 0, octave = 1;             // 0.03: 3 percent faster; 2: heard at double its tempo
    bool tempoIsKnown = false, keyIsKnown = false, energyIsKnown = false;
    KeyRelation relation = KeyRelation::same;
    std::optional<int> shift;                   // semitones that make the keys match, if they don't already
    int energyStep = 0;
    int vocalsFromBar = -1;                     // where singing starts in the next track, -1: nowhere
    bool isSameTrack = false, isOtherVersion = false, isSameArtist = false, isOtherGenre = false;

    float score() const;                        // 0 to 100
    std::string reason() const;
};

struct Entry;
Side sideOf (const Entry&);

FitParts weigh (const Side& current, const Side& next);
}
