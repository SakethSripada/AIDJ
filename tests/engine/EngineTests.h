#pragma once

#include "engine/Player.h"
#include "media/RamPcm.h"
#include <cmath>
#include <functional>
#include <memory>
#include <numbers>

namespace spritz::engine::test
{
inline constexpr double rate = 44100;

/** A sound from a formula, the same on both sides. */
AssetRef soundOf (Frame frames, const std::function<double (Frame)>&);
AssetRef sineAt (double hertz, double level, Frame frames);

/** A short click on every beat, the first one at `first`, both in frames. Louder ones start a bar. */
AssetRef clicksAt (double first, double spacing, Frame frames);
/** Something like a track: kick, bass, chords and hats, at 120 BPM unless told otherwise. */
AssetRef musicAt (double bpm, Frame frames, int stems = 1);

/** One track on one deck, on the beats of the set. */
struct PlannedTrack
{
    int deck = 0;
    AssetRef asset;
    double trackBpm = 120;
    double startBeat = 0, endBeat = 64;                 // of the set
    double trackBeat = 0;                               // where it comes in
    Pitch pitch = Pitch::vinyl;
    std::uint64_t id = 1;
    std::vector<TapeSpan> tape {};                      // else straight on
};

std::shared_ptr<CompiledPlan> planOf (std::vector<PlannedTrack>, std::vector<TempoMap::Point> tempo = { { 0, 120, false } });

/** Everything that comes out of the decks of a player, with the parts of each added up. */
class Stage
{
public:
    explicit Stage (Config config = {}) : owned (std::make_unique<Player> (config)), player (*owned) {}

    void run (Frame frames);
    void runTo (Frame position)                         { run (position - player.position()); }
    void send (Command::What what, Frame at = asSoonAsPossible)     { player.send ({ what, at, 0 }); }

    const std::vector<float>& left (int deck) const     { return decks[(std::size_t) deck]; }
    DeckState state (int deck) const;
    std::vector<Event> takeEvents();
    int count (Event::Kind);

    std::unique_ptr<Player> owned;                      // its queues are too large for the stack of Windows
    Player& player;
    ParamBlock params;

private:
    std::array<DeckSound, maxDecks> sounds;
    std::array<std::vector<float>, maxDecks> decks;
};

/** Where the clicks of a sound are, in frames, to a fraction of one. */
std::vector<double> clicksIn (const std::vector<float>&, std::size_t from = 0);
}
