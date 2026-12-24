#pragma once

#include "music/Track.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <optional>
#include <vector>

namespace aidj::ui
{
/** Tracks on their way from the library to a deck, a crate or the set. */
struct TrackDrag
{
    std::vector<TrackId> tracks;

    juce::var write() const
    {
        juce::Array<juce::var> ids;
        for (const auto id : tracks) ids.add ((juce::int64) id);
        auto* object = new juce::DynamicObject();
        object->setProperty ("tracks", ids);
        return object;
    }

    static std::optional<TrackDrag> read (const juce::var& v)
    {
        const auto* ids = v.getProperty ("tracks", {}).getArray();
        if (ids == nullptr || ids->isEmpty()) return {};
        TrackDrag drag;
        for (auto& id : *ids) drag.tracks.push_back ((juce::int64) id);
        return drag;
    }
};
}
