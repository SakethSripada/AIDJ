#pragma once

#include "engine/Telemetry.h"
#include "ui/Source.h"
#include "ui/plan/PlannedMoves.h"
#include <functional>

namespace spritz::ui
{
/** A line of the panel beside the library. */
struct PanelRow
{
    juce::String lead, title, detail;           // lead: when, or by whom
    enum class Tone { normal, now, quiet } tone = Tone::normal;
    double beat = -1.0;                         // of the set, to look at with a click
    int mix = 0, item = 0;
    bool isAutomatic = false;                   // by the autopilot

    bool operator== (const PanelRow&) const = default;
};

/** What happens next, step by step: what begins at the same beat stands in one row. */
std::vector<PanelRow> nextRows (const PlannedMoves&, const engine::Snapshot&, int most = 14);
/** The tracks that are still to come. */
std::vector<PanelRow> queueRows (const PlannedMoves&, const engine::Snapshot&, const std::function<TrackRef (TrackId)>&);
/** What was changed and asked for, the newest first. */
std::vector<PanelRow> logRows (const session::State*, std::int64_t nowMs);
}
