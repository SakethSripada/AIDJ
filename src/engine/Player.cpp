#include "engine/Player.h"
#include <algorithm>
#include <cmath>

namespace aidj::engine
{
namespace
{
/** How many quanta all decks together may make ahead in one, to get stretchers ready. */
constexpr int spareStepsPerQuantum = 6;

int workspaceFrames (const Stretcher& s)                { return std::max (s.historyLength(), VinylVoice::longestRead()); }

/** What a stretcher has read before it is heard, with some room for tempo changes. */
Frame noticeFor (const Stretcher& s)
{
    return (Frame) ((s.inputLatency() + s.outputLatency()) * 1.1) / quantum * quantum + quantum;
}
}

Player::Player (const Config& c)
    : config (c), time (plans, c.sampleRate), automation (c.sampleRate),
      stretchers (std::clamp (c.decks, 1, maxDecks) + 4, c.sampleRate, c.seed),
      work (workspaceFrames (stretchers.example())),
      tools { time, plans, stretchers, reader, work, c.sampleRate }
{
    VinylVoice::prepare();

    for (int i = 0; i < std::clamp (c.decks, 1, maxDecks); ++i)
        decks.push_back (std::make_unique<Deck> (i, tools, replacements, events));

    shortestNotice = noticeFor (stretchers.example());
    // For the blocks of a device, and the time from asking for the guard to publishing.
    spareNotice = (Frame) (0.1 * c.sampleRate) / quantum * quantum;
    plans.setLookAhead (shortestNotice);
}

Player::~Player()
{
    delete arrivingPlan.load();
    for (const auto& m : overflow) delete m.parcel;
    for (Message m; messages.pop (m);) delete m.parcel;
}

//==============================================================================
void Player::publish (std::shared_ptr<const CompiledPlan> plan)
{
    if (plan == nullptr) return;
    collect();

    auto parcel = std::make_unique<Parcel>();
    parcel->validFrom = plan->validFrom;
    parcel->plan = std::move (plan);

    // One that nobody has seen yet is replaced. It may have changed something earlier than this does.
    if (const std::unique_ptr<Parcel> unseen { arrivingPlan.exchange (nullptr, std::memory_order_acq_rel) })
        parcel->validFrom = std::min (parcel->validFrom, unseen->validFrom);

    arrivingPlan.store (parcel.release(), std::memory_order_release);
}

void Player::post (Message m)
{
    if (! flush() || ! messages.push (m)) overflow.push_back (m);
}

bool Player::flush()
{
    while (! overflow.empty() && messages.push (overflow.front())) overflow.pop_front();
    return overflow.empty();
}

void Player::load (int deck, DeckMedia media)
{
    auto parcel = std::make_unique<Parcel>();
    parcel->media = std::move (media);
    post ({ Message::Kind::load, deck, { Pause { false } }, parcel.release() });
}

void Player::replaceAsset (std::uint64_t track, AssetRef asset)
{
    if (asset == nullptr) return;
    auto parcel = std::make_unique<Parcel>();
    parcel->media.track = track;
    parcel->media.asset = std::move (asset);
    post ({ Message::Kind::replace, 0, { Pause { false } }, parcel.release() });
}

void Player::loadSample (int slot, AssetRef asset, double beats)
{
    auto parcel = std::make_unique<Parcel>();
    parcel->media.asset = std::move (asset);
    parcel->beats = beats;
    post ({ Message::Kind::sample, slot, { Pause { false } }, parcel.release() });
}

bool Player::send (const Command& command)
{
    return flush() && messages.push ({ Message::Kind::command, 0, command, nullptr });
}

void Player::collect()
{
    flush();
    bin.empty();
}

//==============================================================================
void Player::receivePlan()
{
    if (arrivingPlan.load (std::memory_order_relaxed) == nullptr) return;

    const ParcelRef parcel (bin, arrivingPlan.exchange (nullptr, std::memory_order_acquire));
    if (! parcel) return;                               // taken back in between, for a newer one
    const auto revision = parcel.plan()->revision;

    if (! plans.accept (parcel, time.now()))
    {
        report (Event::Kind::planTooLate, revision);
        return;
    }

    for (auto& deck : decks) deck->planArrived();
    report (Event::Kind::planAdopted, revision);
}

void Player::handle (const Message& m, SamplePlayer* sampler)
{
    ParcelRef parcel (bin, m.parcel);

    switch (m.kind)
    {
        case Message::Kind::command:
            if (m.command.at > position())  applyWhenDue (m.command, sampler);
            else                            execute (m.command, sampler);
            break;

        case Message::Kind::load:
            if (m.place >= 0 && m.place < (int) decks.size()) decks[(std::size_t) m.place]->load (std::move (parcel));
            break;

        case Message::Kind::replace:
            for (auto& deck : decks) deck->replace (parcel);
            replacements.add (std::move (parcel));
            break;

        case Message::Kind::sample:
            if (m.place < 0 || m.place >= numSampleSlots) break;
            samples[(std::size_t) m.place] = std::move (parcel);
            break;
    }
}

void Player::applyWhenDue (const Command& command, SamplePlayer* sampler)
{
    // With so many in line, being early is better than being lost.
    if (numWaiting == waitingPlaces) execute (command, sampler);
    else                             waiting[(std::size_t) numWaiting++] = command;
}

void Player::receive (SamplePlayer* sampler) noexcept
{
    receivePlan();

    if (plans.update (time.now()))
    {
        const double before = time.beatAhead (0);
        time.planSwitched();
        automation.planSwitched (plans);
        replacements.keepOnlyThoseIn (*plans.currentRef().plan());

        for (auto& deck : decks)
        {
            deck->setBeatsMoved (time.beatAhead (0) - before);
            deck->planSwitched();
        }
    }

    // In the order in which they were sent, those that waited first.
    int kept = 0;
    for (int i = 0; i < numWaiting; ++i)
    {
        const auto command = waiting[(std::size_t) i];
        if (command.at <= position())   execute (command, sampler);
        else                            waiting[(std::size_t) kept++] = command;
    }
    numWaiting = kept;

    for (Message m; messages.pop (m);) handle (m, sampler);
}

/** With no plan and nothing else playing, the beats of the set go by the deck and not the other way
    round: whoever presses play at a cue wants to hear that cue. */
void Player::alignSetTo (int deck)
{
    const auto& motion = decks[(std::size_t) deck]->handMotion();
    if (plans.currentRef() || ! decks[(std::size_t) deck]->isTaken() || motion.isMoving() || ! motion.locksPhase()) return;
    if (std::none_of (decks.begin(), decks.end(), [] (const auto& d) { return d->isPlaying(); })) time.setBeat (motion.setBeatInPhase());
}

void Player::apply (const AlignSet& c)
{
    if (c.deck >= decks.size() || ! decks[c.deck]->isTaken()) return;
    const auto& motion = decks[c.deck]->handMotion();
    const auto* const plan = plans.currentRef().plan();
    const bool planIsHeard = plan != nullptr && (time.now() < (double) plan->plannedUntil
                                                 || std::any_of (decks.begin(), decks.end(), [] (const auto& d) { return ! d->isTaken() && d->isPlaying(); }));
    if (! motion.hasGrid() || planIsHeard) return;

    // The shortest way that also brings the bars together. After a plan the clock must not go back into it.
    const double before = time.beatAhead (0), way = motion.setBeatHere() - before;
    time.setTempo (motion.setTempoHere(), 0);
    time.setBeat (before + way - 4 * std::floor (way / 4 + (plan != nullptr ? 0.0 : 0.5)));
    for (auto& deck : decks) deck->setBeatsMoved (time.beatAhead (0) - before);
}

void Player::apply (const CopyDeck& c)
{
    if (c.deck < decks.size() && c.from < decks.size() && c.deck != c.from) decks[c.deck]->playLike (*decks[c.from]);
}

void Player::execute (const Command& command, SamplePlayer* sampler)
{
    std::visit ([&] (const auto& c)
    {
        using C = std::decay_t<decltype (c)>;

        if constexpr (std::is_same_v<C, SetParam>)              automation.set (c.id, c.value, (double) c.glideSeconds);
        else if constexpr (std::is_same_v<C, ReleaseParam>)     automation.release (c.id, (double) c.glideSeconds);
        else if constexpr (std::is_same_v<C, SetTempo>)         time.setTempo (c.bpm, (double) c.glideSeconds);
        else if constexpr (std::is_same_v<C, ReleaseTempo>)     time.release (1.0);
        else if constexpr (std::is_same_v<C, Pause>)            paused = c.on;
        else if constexpr (std::is_same_v<C, AlignSet> || std::is_same_v<C, CopyDeck>) apply (c);
        else if constexpr (std::is_same_v<C, PlaySample>)
        {
            if (sampler == nullptr || c.slot >= samples.size() || ! samples[c.slot] || samples[c.slot]->media.asset == nullptr) return;
            const auto& sample = *samples[c.slot].get();
            sampler->play (c.slot, *sample.media.asset, c.gain, c.loops, sample.beats, c.inSync, 0, sample.media.asset->frames(), 0);
            playing[c.slot] = samples[c.slot];
        }
        else if constexpr (std::is_same_v<C, StopSample>)
        {
            if (sampler != nullptr && c.slot < samples.size()) sampler->stop (c.slot);
        }
        else
        {
            if constexpr (std::is_same_v<C, Play>)
                if (c.deck < decks.size()) alignSetTo (c.deck);
            onDeck (c);
        }
    }, command.what);

    if (command.sequence != 0) lastCommand = command.sequence;
    report (Event::Kind::commandApplied, command.sequence);
}

/** Hits of the plan have slots of their own behind those that people fill. */
void Player::playPlannedHits (SamplePlayer& sampler)
{
    for (int slot = 0; slot < Mixer::numSlots; ++slot)
        if (playing[(std::size_t) slot] && ! sampler.isPlaying (slot)) playing[(std::size_t) slot].reset();

    const auto& plan = plans.currentRef();
    if (! plan) return;

    const double start = time.frameAhead (0), end = time.frameAhead (quantum);

    for (const auto& hit : plan.plan()->hits)
    {
        const double wait = (double) hit.at - start;
        const bool beginsNow = wait >= 0 && (double) hit.at < end;
        const bool isMissed = ! hasStarted && wait < 0 && (double) (hit.at + hit.length) > end;
        if (! (beginsNow || isMissed) || hit.asset == nullptr) continue;

        int slot = numSampleSlots;
        while (slot < Mixer::numSlots - 1 && playing[(std::size_t) slot]) ++slot;

        const Frame passed = isMissed ? (Frame) std::llround (-wait) : 0;
        const auto delay = (int) std::clamp (wait * quantum / std::max (1.0, end - start), 0.0, quantum - 1.0);
        sampler.play (slot, *hit.asset, hit.gain, false, 0, false, hit.offset + passed, hit.length - passed, delay);
        playing[(std::size_t) slot] = plan;
    }
}

void Player::render (std::array<DeckSound, maxDecks>& sounds, ParamBlock& params, MixerTime& when, SamplePlayer* sampler) noexcept
{
    tools.spareSteps = spareStepsPerQuantum;

    const double start = time.frameAhead (0), end = time.frameAhead (quantum);
    when = { position(), time.beatAhead (0), (time.beatAhead (quantum) - time.beatAhead (0)) / quantum };
    automation.render (start, end, params);

    if (sampler != nullptr) playPlannedHits (*sampler);

    const auto* const plan = plans.currentRef().plan();
    if (plan != nullptr && plan->plannedUntil > 0 && start < (double) plan->plannedUntil && end >= (double) plan->plannedUntil)
        report (Event::Kind::planEnded, 0);

    // The pitch is set for sound that comes out of the stretcher later.
    const double later = time.frameAhead ((double) stretchers.example().outputLatency());

    for (std::size_t i = 0; i < sounds.size(); ++i)
    {
        auto& sound = sounds[i];
        sound.isSilent = true;
        sound.hasStems = false;
        if (i >= decks.size()) continue;

        for (auto& stem : sound.stems) stem.channels = {};
        const auto pitch = deckParam ((int) i, DeckParam::semitones);
        decks[i]->render (sound, automation.valueAt (pitch, plans, later));
    }

    for (auto& deck : decks) deck->advance();
    time.advance();
    tools.clock += quantum;
    hasStarted = true;
}

void Player::seek (Frame frame) noexcept
{
    receivePlan();
    if (plans.update ((double) frame)) replacements.keepOnlyThoseIn (*plans.currentRef().plan());
    time.seek (std::max<Frame> (0, frame) / quantum * quantum);
    automation.restart();
    automation.planSwitched (plans);
    for (auto& deck : decks) deck->restart();
    hasStarted = false;
}

void Player::describe (Snapshot& s) const noexcept
{
    s.frame = position();
    s.beat = time.beatAhead (0);
    s.bpm = time.bpm();
    s.isPaused = paused;
    s.lastCommand = lastCommand;
    s.tempoIsTaken = time.isTaken();

    if (const auto* const plan = plans.newest())
    {
        s.planRevision = plan->revision;
        s.plannedUntil = plan->plannedUntil;
    }

    for (std::size_t d = 0; d < decks.size(); ++d) decks[d]->describe (s.decks[d]);

    for (int d = 0; d < maxDecks; ++d)
    {
        auto& held = s.deckHeld[(std::size_t) d];
        held = {};

        for (int i = 0; i < numDeckParams; ++i)
        {
            const ParamId id { (std::uint8_t) d, (std::uint8_t) i };
            s.deckValues[(std::size_t) d][(std::size_t) i] = automation.current (id);
            if (automation.isHeld (id)) held[(std::size_t) i / 64] |= std::uint64_t { 1 } << (i % 64);
        }
    }

    s.masterHeld = 0;
    for (int i = 0; i < numMasterParams; ++i)
    {
        const ParamId id { ParamId::masterScope, (std::uint8_t) i };
        s.masterValues[(std::size_t) i] = automation.current (id);
        if (automation.isHeld (id)) s.masterHeld |= 1u << i;
    }
}
}
