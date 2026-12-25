#pragma once

#include "ui/Source.h"
#include "ui/plan/PlannedMoves.h"
#include <map>
#include <set>

namespace spritz::ui
{
/** A set that plays without a sound: made-up tracks, a plan, and an engine that only counts. The decks obey
    the buttons well enough to try the window out, and every call is noted for the tests. */
class DemoSource final : public Source
{
public:
    enum class Scene
    {
        beforeMix, inMix, fourDecks,            // an agent plays
        heldByHand,                             // the same, with some controls held by a person
        takenOver, givingBack,
        autopilot,                              // the agent went silent
        byHand,                                 // no agent and no plan, two tracks played by hand
        looping, empty
    };

    explicit DemoSource (Scene = Scene::beforeMix, int tracks = 214);
    ~DemoSource() override;

    /** Goes on by itself from one advance() to the next. */
    void setRunning (bool r)                    { isRunning = r; }
    void jumpTo (double setBeat);
    /** What was asked of it since the last call, such as "press 0 play". */
    std::vector<std::string> takeCalls()        { return std::exchange (calls, {}); }
    /** For changing what doesn't change by itself. The old state stays as it was. */
    session::State& editState();
    engine::Snapshot& editSnapshot()            { return now; }
    booth::DeckStatus& editDeck (int d)         { return statuses[(std::size_t) d]; }

    void advance (double seconds) override;
    const engine::Snapshot& snapshot() const override               { return now; }
    std::shared_ptr<const session::State> state() const override    { return current; }
    const booth::DeckStatus& deck (int d) const override            { return statuses[(std::size_t) d]; }
    AudioStatus audio() const override          { return { 48000.0, 5.3, 256, true }; }
    TrackRef track (TrackId) const override;
    std::shared_ptr<const analysis::Waveform> waveform (TrackId) override;
    juce::Image artwork (TrackId) override;

    void press (int deck, booth::Button, int argument) override;
    void release (int deck, booth::Button, int argument) override;
    booth::Booth::LoadResult load (int deck, TrackId, bool evenIfPlaying) override;
    void eject (int deck) override;
    void copyDeck (int from, int to) override;
    void set (engine::ParamId, float value) override;
    void letGo (engine::ParamId) override;
    void letGoOfAll() override;
    void setFilter (int deck, float position) override;
    float filter (int deck) const override      { return filters[(std::size_t) deck]; }
    void setTempo (int deck, double rate) override;
    void setTempoRange (int deck, float range) override;
    void seek (int deck, double seconds) override;
    void nudge (int deck, double beats) override;
    void scratch (int deck, float rate) override;
    void endScratch (int deck) override;
    void setLoop (int deck, double startBeat, double beats) override;
    void giveBackDeck (int deck) override;

    void startSet() override;
    void pauseSet (bool) override;
    void endSet() override;
    void takeOver() override;
    void giveBack() override;
    void keepPlaying (int bars) override        { note ("keepPlaying " + std::to_string (bars)); }
    void skipToNext() override                  { note ("skipToNext"); }
    void setAutopilot (bool on) override        { note (on ? "autopilot on" : "autopilot off"); editState().autopilotIsOn = on; }
    void record (bool on) override              { note (on ? "record on" : "record off"); editState().isRecording = on; }
    void undo() override                        { note ("undo"); }
    void request (const std::string& text) override                 { note ("request " + text); session::Request r; r.id = 1; r.text = text; editState().requests.push_back (r); }
    void answerProposal (int id, bool yes) override;
    void edit (const std::string& script, const std::string& label, std::function<void (std::string)>) override;

    int libraryVersion() const override         { return version; }
    bool hasMusic() const override                              { return ! collection.empty(); }
    void search (const library::Query&, std::function<void (library::Matches)>) override;
    std::vector<library::Crate> crates() const override             { return shelves; }
    void createCrate (const library::Crate&, std::function<void (library::CrateId)>) override;
    void updateCrate (const library::Crate&) override;
    void removeCrate (library::CrateId) override;
    void addToCrate (library::CrateId, const std::vector<TrackId>&, int position) override;
    void removeFromCrate (library::CrateId, const std::vector<int>& positions) override;
    void moveInCrate (library::CrateId, const std::vector<int>& positions, int to) override;
    void updateTrack (const Track&) override;
    void setGrid (TrackId, const BeatGrid&) override;
    void undoInLibrary (std::function<void (std::string)>) override;
    void removeTracks (const std::vector<TrackId>&) override;
    void analyze (const std::vector<TrackId>&) override             { note ("analyze"); }
    void separate (const std::vector<TrackId>&) override            { note ("separate"); }
    void import (const std::vector<std::string>&) override          { note ("import"); }
    void exportTracks (const std::vector<TrackId>& ids, const std::string&, Done done) override     { note ("exportTracks " + std::to_string (ids.size())); done ({}); }
    void exportHistory (const std::string&, Done done) override     { note ("exportHistory"); done ({}); }
    void exportSet (const std::string&, Done done) override         { note ("exportSet"); done ({}); }
    void preview (TrackId id, double from) override                 { note ("preview " + std::to_string (id)); listening = { id, from }; }
    void stopPreview() override                 { note ("stopPreview"); listening = {}; }
    Preview previewed() const override          { return listening; }

    const session::SamplePads::List& samples() const override       { return pads; }
    std::vector<std::string> sampleNames() const override           { return { "air horn", "impact", "riser 8" }; }
    void pressSample (int slot) override        { note ("pressSample " + std::to_string (slot)); now.samplesPlaying |= 1u << slot; }
    void releaseSample (int slot) override      { note ("releaseSample " + std::to_string (slot)); now.samplesPlaying &= ~(1u << slot); }
    void stopSamples() override                 { note ("stopSamples"); now.samplesPlaying = 0; }
    void putSample (int slot, const session::SamplePad& p) override { note ("putSample " + std::to_string (slot) + " " + p.sound); pads[(std::size_t) slot] = p; }
    void resetSamples() override                { note ("resetSamples"); }
    void catchLoop (int deck, int slot) override                    { note ("catchLoop " + std::to_string (deck) + " " + std::to_string (slot)); }

private:
    std::vector<std::shared_ptr<Track>> collection;
    std::map<TrackId, std::shared_ptr<const analysis::Waveform>> waves;
    std::map<TrackId, juce::Image> pictures;
    std::vector<library::Crate> shelves;
    std::map<library::CrateId, std::vector<TrackId>> contents;
    std::set<TrackId> removed;
    /** The library before a change, and what the change was. */
    struct Before
    {
        std::vector<std::shared_ptr<Track>> collection;
        std::vector<library::Crate> shelves;
        std::map<library::CrateId, std::vector<TrackId>> contents;
        std::set<TrackId> removed;
        std::string change;
    };
    std::vector<Before> history;
    std::shared_ptr<session::State> current;
    PlannedMoves moves;
    engine::Snapshot now;
    std::array<booth::DeckStatus, engine::maxDecks> statuses;
    std::array<float, engine::maxDecks> filters {};
    std::array<double, engine::maxDecks> tempos {};
    std::array<std::pair<TrackId, double>, engine::maxDecks> ejected {};    // and where it was
    std::vector<std::string> calls;
    Preview listening;
    session::SamplePads::List pads;
    double last = 0.0;
    int version = 1;
    bool isRunning = true;

    void note (std::string call)                { calls.push_back (std::move (call)); }
    void remember (std::string change);
    void replace (const Track&);
    void count (library::CrateId);
    void setUp (Scene);
    void putOn (int deck, std::size_t track, double beat, bool isPlaying);
    void setHeld (engine::ParamId, bool);
    void take (int deck);
    void follow (double elapsed);
    void followPlan (int deck);
    void measure();
};
}
