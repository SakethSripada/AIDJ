#pragma once

#include "Desk.h"
#include <functional>
#include <mutex>

/** The booth as controllers play it. What goes beyond the booth, such as moving through the library, is the
    window's, and is called from the thread of the port. */
namespace spritz::midi
{
class BoothDesk : public Desk
{
public:
    struct Rest
    {
        std::function<void (int deck)> load;                        // what is selected
        std::function<void (int rows)> browse, browseLists;
        std::function<void()> open;
        std::function<void (int slot, bool isDown)> sample;
    };

    BoothDesk (booth::Booth&, const engine::Engine&, Rest);

    DeckView deck (int) const override;
    float value (engine::ParamId) const override;

    void press (int deck, booth::Button, int argument) override;
    void release (int deck, booth::Button, int argument) override;

    void set (engine::ParamId, float value) override;
    void hold (engine::ParamId) override;
    void letGo (engine::ParamId) override;

    float filter (int deck) const override;
    void setFilter (int deck, float) override;
    float tempo (int deck) const override;
    void setTempo (int deck, float) override;
    void nextTempoRange (int deck) override;

    void nudge (int deck, double beats) override;
    void scratch (int deck, float rate) override;
    void endScratch (int deck) override;
    void seek (int deck, double seconds) override;

    void load (int deck) override;
    void eject (int deck) override;
    void giveBack (int deck) override;
    void browse (int rows) override;
    void browseLists (int rows) override;
    void open() override;
    void sample (int slot, bool isDown) override;
    bool samplePlays (int slot) const override;
    float masterLevel() const override;

private:
    /** What the engine did last, one block old at most. Holds the lock as long as `look` takes. */
    template <class Look>
    auto from (Look&& look) const
    {
        const std::lock_guard lock (mutex);
        refresh();
        return look (latest);
    }
    void refresh() const;

    booth::Booth& booth;
    const engine::Engine& engine;
    Rest rest;

    // Lamps ask for hundreds of values at a time, and each would copy the whole picture.
    mutable std::mutex mutex;
    mutable engine::Snapshot latest;
    mutable std::int64_t takenAt = -1;          // microseconds
    mutable Frame rendered = -1;
};
}
