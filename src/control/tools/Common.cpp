#include "control/script/Statements.h"
#include "control/tools/Tool.h"

namespace spritz::control
{
Status mustBeAllowed (const session::Actor& by, session::Permission needed, std::string_view what)
{
    if (by.permission >= needed) return Ok {};
    return Error { std::string (what) + " needs the permission " + std::string (nameOf (needed)) + ", and you have " + std::string (nameOf (by.permission))
                   + ". Only the human can change that, in Spritz DJ under the agent's name" };
}

Result<TrackRef> trackFor (const Call& c, std::string_view ref)
{
    auto id = refNumber (ref, 't');

    if (const auto item = (int) refNumber (ref, 'i'); item != 0)
    {
        const auto* found = c.state->plan != nullptr ? c.state->plan->item (item) : nullptr;
        if (found == nullptr) return Error { "there is no item " + std::string (ref) + " in the plan" };
        id = found->track;
    }

    if (id == 0) return Error { foreign (ref, 40) + " isn't a track or item; write t812 or i7" };
    const auto track = c.host.tracks().find (id);
    if (track == nullptr) return Error { "there is no track t" + std::to_string (id) + "; library finds them" };
    return track;
}
}
