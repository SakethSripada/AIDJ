#pragma once

#include "engine/Engine.h"
#include <functional>

namespace spritz::booth
{
/** Sends commands to the engine and knows which of them it has carried out, so that a button that is pressed right
    after another one doesn't judge by a picture from before it. */
class EngineLink
{
public:
    explicit EngineLink (engine::Engine& e) : engine (e) { refresh(); }

    /** False if audio isn't running and the queue is full. */
    bool send (engine::Command::What);
    std::uint32_t lastSent() const                      { return sequence; }
    bool hasDone (std::uint32_t command) const          { return (std::int32_t) (picture.lastCommand - command) >= 0; }

    void refresh();
    const engine::Snapshot& snapshot() const            { return picture; }

    void setLatency (double seconds, std::function<std::uint64_t()> clockNs);
    /** How long ago what is heard now was rendered, in seconds. */
    double lag() const                                  { return heardLater; }

    /** The tempo of the set, including what has just been sent. */
    double bpm() const                                  { return tempoSentAt == 0 || hasDone (tempoSentAt) ? picture.bpm : sentBpm; }
    void setTempo (double bpm);
    /** After a command that changes it in another way. */
    void expectTempo (double bpm)                       { sentBpm = bpm; tempoSentAt = sequence; }
    void releaseTempo();

    /** Whether the set belongs to a plan now, so that hands follow it and not the other way round. */
    bool planIsRunning() const;

    double sampleRate() const                           { return engine.config().sampleRate; }

    engine::Engine& engine;

private:
    engine::Snapshot picture;
    std::uint32_t sequence = 0, tempoSentAt = 0;
    double sentBpm = 120, latency = 0, heardLater = 0;
    std::function<std::uint64_t()> clock;
};
}
