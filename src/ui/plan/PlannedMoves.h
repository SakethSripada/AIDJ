#pragma once

#include "session/Session.h"
#include "ui/wave/BandColumns.h"
#include <juce_core/juce_core.h>
#include <optional>

namespace aidj::ui
{
/** Something that the plan will do to a deck, as it is drawn on the wave and listed under Next. */
struct PlannedMove
{
    enum class Kind { start, end, glide, jump, loop, skip };

    Kind kind = Kind::glide;
    int deck = 0;
    double startBeat = 0, endBeat = 0;          // of the set; the same for what happens at once
    juce::String label;                         // "Bass out, 4 bars"
    int mix = 0, item = 0;                      // where it comes from, 0 for neither
    std::optional<engine::ParamId> param;
    float from = 0, to = 0;                     // in the unit of the parameter

    bool isPoint() const                        { return endBeat <= startBeat; }
    bool operator== (const PlannedMove&) const = default;
};

/** The plan of a set, looked at as what happens when. Made again whenever the plan has changed. */
class PlannedMoves
{
public:
    /** Returns whether anything is different. `tracks` gives names of cues. */
    bool update (std::shared_ptr<const session::State>, const std::function<TrackRef (TrackId)>& tracks);

    /** In the order of their starts. */
    const std::vector<PlannedMove>& all() const         { return moves; }
    const session::State* state() const                 { return current.get(); }

    /** What the plan has a parameter of an item at, at a beat of the set, if it says anything about it. */
    std::optional<float> valueAt (int item, std::uint8_t deckParam, double setBeat) const;
    /** How loud the bands and stems of an item are planned to be; what the plan leaves alone is taken from `now`. */
    SoundGains soundAt (int item, double setBeat, const SoundGains& now) const;
    bool changesSound (int item) const;

private:
    struct Span { double start, end; std::uint8_t param; plan::Curve curve; };

    std::shared_ptr<const session::State> current;
    std::vector<PlannedMove> moves;
    std::map<int, std::vector<Span>> spans;     // by item

    void addLanes (const std::vector<plan::Lane>&, int item, int mix, int deck, double startBeat, double endBeat);
};

/** What a person calls a parameter in a sentence: "Bass", "Vocals", "Echo". */
juce::String wordFor (engine::ParamId);
/** What a mix is, in one short sentence: "Bass swap, 16 bars". */
juce::String describe (const plan::Mix&);
}
