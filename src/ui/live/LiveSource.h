#pragma once

#include "devices/CardStream.h"
#include "ui/Source.h"
#include "ui/live/HeardSnapshots.h"
#include "ui/live/Pictures.h"
#include "ui/live/PreviewPlayer.h"

namespace spritz::ui
{
/** The running session as the window sees it. What the session may take a moment for is done by other threads, in
    the order it was asked for, so that a frame is never late. */
class LiveSource final : public Source, public devices::Player
{
public:
    explicit LiveSource (std::shared_ptr<session::Session>);
    ~LiveSource() override;

    /** What the sound card is like now, asked in every frame. */
    std::function<AudioStatus()> audioStatus;
    /** Something couldn't be done, for a line in the window. */
    std::function<void (const std::string&)> onProblem;

    // The audio thread and what comes before it ------------------------------------------------------
    void prepare (double rate, int maxFrames) override;
    void process (const session::AudioLoop::Buses&, int frames, std::uint64_t heardAt) noexcept override;

    /** Everything goes silent over a second, for the end of the program. */
    void fadeOut()                              { isEnding = true; }
    bool isSilent() const                       { return isEnding && endGain.load() <= 0.0f; }

    // Source -----------------------------------------------------------------------------------------
    void advance (double seconds) override;
    const engine::Snapshot& snapshot() const override               { return heard; }
    std::shared_ptr<const session::State> state() const override    { return current; }
    const booth::DeckStatus& deck (int d) const override            { return decks[(std::size_t) d]; }
    AudioStatus audio() const override                              { return audioStatus ? audioStatus() : AudioStatus(); }
    TrackRef track (TrackId id) const override                      { return library.find (id); }
    std::shared_ptr<const analysis::Waveform> waveform (TrackId id) override    { return pictures.waveform (track (id)); }
    juce::Image artwork (TrackId id) override                       { return pictures.artwork (track (id)); }

    void press (int deck, booth::Button b, int argument) override   { booth.press (deck, b, argument); }
    void release (int deck, booth::Button b, int argument) override { booth.release (deck, b, argument); }
    booth::Booth::LoadResult load (int deck, TrackId, bool evenIfPlaying) override;
    void eject (int deck) override                                  { booth.eject (deck); }
    void copyDeck (int from, int to) override                       { booth.copyDeck (from, to); }
    void set (engine::ParamId p, float value) override              { booth.set (p, value); }
    void letGo (engine::ParamId p) override                         { booth.letGo (p); }
    void letGoOfAll() override                                      { booth.letGoOfAll(); }
    void setFilter (int deck, float position) override              { booth.setFilter (deck, position); }
    float filter (int deck) const override                          { return booth.filter (deck); }
    void setTempo (int deck, double rate) override                  { booth.setTempo (deck, rate); }
    void setTempoRange (int deck, float range) override             { booth.setTempoRange (deck, range); }
    void seek (int deck, double seconds) override                   { booth.seek (deck, seconds); }
    void nudge (int deck, double beats) override                    { booth.nudge (deck, beats); }
    void scratch (int deck, float rate) override                    { booth.scratch (deck, rate); }
    void endScratch (int deck) override                             { booth.endScratch (deck); }
    void setLoop (int deck, double startBeat, double beats) override { booth.setLoop (deck, startBeat, beats); }
    void giveBackDeck (int deck) override                           { booth.giveBack (deck); }

    void startSet() override;
    void pauseSet (bool) override;
    void endSet() override;
    void takeOver() override;
    void giveBack() override;
    void keepPlaying (int bars) override;
    void skipToNext() override;
    void setAutopilot (bool) override;
    void record (bool) override;
    void undo() override;
    void request (const std::string&) override;
    void answerProposal (int id, bool shouldAccept) override;
    void edit (const std::string& script, const std::string& label, std::function<void (std::string)>) override;

    int libraryVersion() const override                             { return version; }
    bool hasMusic() const override                                  { return library.size() > 0; }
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
    void analyze (const std::vector<TrackId>&) override;
    void separate (const std::vector<TrackId>&) override;
    void import (const std::vector<std::string>& paths) override;

    void exportTracks (const std::vector<TrackId>&, const std::string& file, Done) override;
    void exportHistory (const std::string& file, Done) override;
    void exportSet (const std::string& file, Done) override;

    void preview (TrackId, double from) override;
    void stopPreview() override;
    Preview previewed() const override;

    const session::SamplePads::List& samples() const override       { return pads; }
    std::vector<std::string> sampleNames() const override           { return session->sampleNames(); }
    void pressSample (int slot) override;
    void releaseSample (int slot) override                          { session->pads().release (slot); }
    void stopSamples() override                                     { session->pads().stopAll(); }
    void putSample (int slot, const session::SamplePad& p) override { session->pads().put (slot, p); }
    void resetSamples() override                                    { session->pads().reset(); }
    void catchLoop (int deck, int slot) override                    { act ([this, deck, slot] { return session->catchLoop (deck, slot); }); }

    session::Session& running()                                     { return *session; }

private:
    const std::shared_ptr<session::Session> session;
    library::Library& library;
    booth::Booth& booth;
    const session::Actor person;

    std::shared_ptr<const session::State> current;
    engine::Snapshot heard;
    HeardSnapshots snapshots;
    std::array<booth::DeckStatus, engine::maxDecks> decks;
    session::SamplePads::List pads;
    int padsVersion = 0;
    std::atomic<double> latency { 0 };          // from the time that a block has to when its end is heard

    std::atomic<bool> isEnding { false };
    std::atomic<float> endGain { 1 };
    double cardRate = 48000;

    PreviewPlayer previewer;
    TrackRef listening;
    double listenFrom = 0;                      // seconds, until its sound is there
    int previewNumber = 0;

    int version = 1, listener = 0;
    std::vector<library::Crate> shelves;
    std::atomic<bool> isRenewing { false };

    // Last, so that they stop before anything that their work uses is gone.
    Pictures pictures;
    Errands acts, reads, sounds;

    void libraryChanged (const std::vector<TrackId>&);
    void renewCrates();
    void act (std::function<Status()>);
    void fadeAll (const session::AudioLoop::Buses&, int frames) noexcept;
    void tell (const Status&);
};
}
