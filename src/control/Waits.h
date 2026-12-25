#pragma once

#include "control/Host.h"
#include <optional>
#include <string>

namespace spritz::control
{
/** What an agent wants to be woken for: "runway<300, human, x7, i8:65". */
class WaitFor
{
public:
    static Result<WaitFor> parse (std::string_view, const session::State&, const TrackSource&);

    bool wakes (const session::LogEntry&) const;

    /** Conditions of the plan that hold right now, in words for the reply; empty if none does. */
    std::string holds (const Host&, const session::State&) const;

private:
    bool mix = false, item = false, human = false, request = false, problem = false, proposal = false, job = false;
    std::optional<double> runway;
    struct Place { int item = 0; double bar = 0; };
    std::vector<Place> places;
};

/** How long this program waits for a tool's answer before it gives up, less a margin. Nothing if it isn't known. */
std::optional<int> longestWait (std::string_view client);
}
