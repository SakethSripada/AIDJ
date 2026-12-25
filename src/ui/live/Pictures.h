#pragma once

#include "analysis/Analyzer.h"
#include "music/Track.h"
#include "ui/live/Errands.h"
#include <juce_graphics/juce_graphics.h>
#include <list>
#include <map>

namespace spritz::ui
{
/** Waveforms and covers of tracks, read from the cache by a thread of its own and kept while they are used. */
class Pictures
{
public:
    explicit Pictures (analysis::Cache& c) : cache (c) {}

    /** Null until it has been read. */
    std::shared_ptr<const analysis::Waveform> waveform (const TrackRef&);
    juce::Image artwork (const TrackRef&);

    /** The track was analyzed, or its file has moved. The old picture stays until the new one is there. */
    void renew (TrackId);
    void renewAll();

private:
    /** The things that were asked for last. One that wasn't found is kept too, so that it isn't looked for in
        every frame. */
    template <class Thing>
    struct Shelf
    {
        struct Slot { TrackId id; Thing thing {}; int read = 0, wanted = 1; bool isWaiting = false; };
        std::list<Slot> slots;                  // the last used first
        std::map<TrackId, typename std::list<Slot>::iterator> places;
        std::size_t most;

        explicit Shelf (std::size_t m) : most (m) {}

        /** Null if it isn't there. */
        Slot* find (TrackId id)
        {
            const auto place = places.find (id);
            if (place == places.end()) return nullptr;
            slots.splice (slots.begin(), slots, place->second);
            return &slots.front();
        }
        Slot& findOrAdd (TrackId id)
        {
            if (auto* slot = find (id)) return *slot;
            slots.push_front ({ id });
            places[id] = slots.begin();
            if (slots.size() > most)
            {
                places.erase (slots.back().id);
                slots.pop_back();
            }
            return slots.front();
        }
    };

    analysis::Cache& cache;
    Shelf<std::shared_ptr<const analysis::Waveform>> waves { 200 };
    Shelf<juce::Image> covers { 60 };
    Errands reading;

    template <class Thing, class Read>
    Thing get (Shelf<Thing>&, const Track&, Read);
};
}
