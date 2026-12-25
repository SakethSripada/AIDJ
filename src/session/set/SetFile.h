#pragma once

#include "critic/Critic.h"
#include "engine/Engine.h"

namespace spritz::session
{
/** Renders a whole set to a WAV or FLAC file with the engine that plays it live, however long it is: only the
    tracks that are heard and the next ones are in memory. `sources.asset` may take its time. */
Status renderToFile (const plan::SetPlan&, const critic::Sources&, const engine::Config&, const std::string& file,
                     const std::function<bool (double)>& keepGoing = {});
}
