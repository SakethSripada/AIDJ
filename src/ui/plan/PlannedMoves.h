#pragma once

#include "session/Session.h"
#include "ui/wave/BandColumns.h"
#include <juce_core/juce_core.h>
#include <optional>

namespace spritz::ui
{
/** Something that the plan will do to a deck, as it is drawn on the wave and listed under Next. */
struct PlannedMove
{
    enum class Kind { start, end, glide, jump, loop, skip, gesture };

    Kind kind = Kind::glide;
    int deck = 0;
    double startBeat = 0, endBeat = 0;          // of the set; the same for what happens at once
    juce::String label;                         // "Bass out, 4 bars"
    int mix = 0, item = 0;                      // where it comes from, 0 for neither
    std::optional<engine::ParamId> param;
    float from = 0, to = 0;                     // in the unit of the parameter
    int step = -1;                              // of its curve
    int gesture = 0;                            // a scratch, a build or the like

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

    /** The change of the plan that moves this by some beats, or takes it out. Empty if it can't be done to it,
        as with what has begun or is about to. */
    std::string moveScript (const PlannedMove&, double beats, double nowBeat) const;
    std::string removeScript (const PlannedMove&, double nowBeat) const;
    /** Puts a scratch, a build or the like at the bar nearest to a beat of the set. Empty where the plan has no track
        on that deck, or where it is too late. */
    std::string addScript (int deck, double setBeat, std::string_view move, double nowBeat) const;
    /** What begins within two bars stays as it is, so that nothing shifts under the playhead. */
    static constexpr double lockedBeats = 8.0;

private:
    void addGestures();
    const plan::Lane* laneOf (const PlannedMove&) const;
    std::string scriptFor (const PlannedMove&, const plan::Lane&) const;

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
