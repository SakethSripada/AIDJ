#pragma once

#include "control/script/Changes.h"

namespace spritz::control
{
/** One edit of the plan by script, up to the point where it would be compiled and published. */
struct ScriptEdit
{
    const plan::SetPlan& current;
    const TrackSource& tracks;
    std::string_view script;
    std::string author, why;

    const plan::Timeline* timeline = nullptr;   // of the current plan; null if nothing plays, and then nothing is too late
    double fenceBeat = 0;
    bool shiftIfLate = false;

    std::vector<Change> byOthers {};            // since the revision that the author last read
    std::string others {};                      // who made them, for the message: "gemini in r44"
};

struct EditedPlan
{
    plan::SetPlan plan;
    std::vector<Change> changes;
    std::vector<std::string> notices;
};

/** All of the script, or an error that names every line that is wrong. */
Result<EditedPlan> edit (const ScriptEdit&);
}
