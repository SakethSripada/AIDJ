#pragma once

#include "engine/Parameters.h"
#include "music/Track.h"
#include <optional>
#include <string>
#include <variant>
#include <vector>

/** The set as people and agents write it: tracks, the mixes between them, and what is laid on top.

    Nothing in it is an absolute time. An item is anchored to the one before it, a mix to a bar of the
    outgoing track, and the bars of a mix count from its own start, so changing something early in the set
    never breaks what was written for later.

    Bars are kept from 0 here and shown from 1; see Notation.h. A bar is four beats. */
namespace spritz::plan
{
/** How a value moves. A curve has a first value and then steps, in order of time. */
struct Curve
{
    enum class Shape : std::uint8_t { jump, glide, smooth, exponential };

    struct Step
    {
        double startBar = 0, endBar = 0;        // the same for a jump
        float value = 0;                        // reached at endBar, in the unit of the parameter
        Shape shape = Shape::jump;
        bool operator== (const Step&) const = default;
    };

    float first = 0;
    std::vector<Step> steps;

    /** Glides go evenly in what is heard: gains in decibels, to and from silence with equal power, Hz in
        octaves. Everything else goes in a straight line. */
    float valueAt (double bar, engine::ParamInfo::Unit = engine::ParamInfo::Unit::gain) const;
    bool operator== (const Curve&) const = default;
};

/** One parameter of a deck that moves: "low", "vocals", "echo", "echo.time". See engine::deckParameters().
    Three more exist only in plans:

    "loop"     how many beats repeat from where the track is when the lane says so. Another length starts from the
               same place, and off goes on behind the loop. Its values jump, never glide.
    "shift"    how many beats before (less than 0) or after its usual place the track is played, as with cue pads. Its
               values jump. Back at 0 it is where it would have been.
    "platter"  the speed of the record in relation to its tempo, without key lock: 0 is a stop, less goes backward.
               Back at 100% it is where it would have been. */
struct Lane
{
    std::string param;
    Curve curve;
    bool isFromStyle = false;                   // written by the mix's style, and again when the mix changes
    bool operator== (const Lane&) const = default;
};

/** Repeats bars of a track: at `bar`, the `bars` that begin there play `times` times instead of once. */
struct Loop
{
    double bar = 0, bars = 4;
    int times = 2;
    bool operator== (const Loop&) const = default;
};

/** Goes from one place of a track to another without a gap, such as over a second verse. */
struct Skip
{
    double fromBar = 0, toBar = 0;
    bool operator== (const Skip&) const = default;
};

/** A track in the set. Its lanes count bars from `inBar`, as heard, so loops push later ones back. */
struct Item
{
    int id = 0;                                 // i7. Permanent and never reused, like the others below
    TrackId track = 0;
    double inBar = 0;                           // where in the track it is entered
    double outBar = 0;                          // where it ends if no mix follows; 0 for the end of the track
    std::vector<Loop> loops;
    std::vector<Skip> skips;
    int semitones = 0;
    float gainDb = 0;                           // on top of the matched loudness
    double tempoRatio = 1;                      // 0.5 or 2: its beats count half or double
    bool keyLock = true;
    std::vector<Lane> lanes;

    bool isAutomatic = false;                   // put there by the autopilot, so anyone may replace it
    std::string author, why;
    bool operator== (const Item&) const = default;
};

/** From one item to the next. */
struct Mix
{
    int id = 0;                                 // x7
    int from = 0, to = 0;                       // items
    double atBar = 0;                           // of the outgoing track, where the mix begins
    double inBar = 0;                           // of the incoming track, what is heard then
    double bars = 16;
    double switchBar = 8;                       // from the start of the mix: the downbeat where the new track takes over
    std::string style;                          // "bass swap", see Styles.h. Empty: only the lanes below
    std::vector<Lane> outLanes, inLanes;        // in bars of the mix
    std::optional<Curve> tempo;                 // BPM over the bars of the mix; without it a style decides

    std::string author, why;
    std::vector<std::string> intended;          // faults that are on purpose, by the critic's names: "bass gap"
    bool operator== (const Mix&) const = default;
};

/** Another track on top, for a mashup: an acapella, drums, a riff. */
struct Layer
{
    int id = 0;                                 // l3
    int over = 0;                               // the item it is anchored to
    double atBar = 0;                           // of that item's track
    TrackId track = 0;
    double inBar = 0, bars = 16;                // of its own track
    StemMask stems = allStems;
    std::vector<Loop> loops;
    int semitones = 0;
    float gainDb = 0;
    double tempoRatio = 1;
    std::vector<Lane> lanes;                    // in bars from its start

    std::string author, why;
    bool operator== (const Layer&) const = default;
};

/** A one-shot from the sampler. */
struct Hit
{
    int id = 0;                                 // h2
    int over = 0;                               // item
    double atBar = 0;                           // of its track
    std::string sample;                         // a name from the sample bank: "impact", "riser 8"
    float gainDb = 0;
    bool endsThere = false;                     // for risers: the sound ends at atBar instead of starting there
    std::string author;
    bool operator== (const Hit&) const = default;
};

/** Something that DJs do with their hands, by its name: "scratch", "roll build". See Moves.h. It becomes lanes when the
    plan is compiled, so that here it stays one thing which can be moved, changed and taken away. */
struct Gesture
{
    int id = 0;                                 // m4
    int over = 0;                               // item
    double atBar = 0;                           // of its track
    std::string move;
    double bars = 1;
    float amount = 1;                           // of its filters and effects, 0 to 1
    std::vector<float> notes;                   // semitones, for "tone play"
    std::string author;
    bool operator== (const Gesture&) const = default;
};

struct SetPlan
{
    double startBpm = 0;                        // 0: that of the first track
    std::vector<Item> items;                    // in the order they are heard
    std::vector<Mix> mixes;                     // one between each two neighbors
    std::vector<Layer> layers;
    std::vector<Hit> hits;
    std::vector<Gesture> gestures;
    int nextId = 1;

    std::string goal;                           // what the set should do, in words

    const Item* item (int id) const;
    Item* item (int id);
    const Mix* mix (int id) const;
    Mix* mix (int id);
    const Layer* layer (int id) const;
    const Mix* mixInto (int item) const;
    const Mix* mixOutOf (int item) const;
    const Item* before (int item) const;
    const Item* after (int item) const;

    bool operator== (const SetPlan&) const = default;
};
}
