#include "base/Text.h"
#include "control/script/Statements.h"
#include "control/script/Values.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include <algorithm>

namespace spritz::control
{
using namespace session;

ToolReply editTool (const Call& c, std::vector<Agent::Done>& done)
{
    if (const auto allowed = mustBeAllowed (c.by, Permission::suggest, "edit"); ! allowed) return allowed.error();

    EditRequest request;
    request.script = c.text ("script");
    request.label = oneLine (dsp::trimmed (c.text ("label")), 80);
    request.why = oneLine (dsp::trimmed (c.text ("why")), 300);
    request.by = c.by;
    request.base = c.number ("base");
    request.shiftIfLate = c.text ("late") == "shift";
    if (request.script.size() > 64 * 1024) return Error { "the script is longer than 64 KB; send it in smaller parts" };
    if (request.label.empty()) return Error { "label is empty; name the change in a few words" };

    const auto mode = c.text ("mode");
    const bool mustPropose = mode != "check" && c.by.permission == Permission::suggest;
    using How = EditRequest::How;
    request.how = mode == "check" ? How::check : mode == "propose" || mustPropose ? How::propose : How::apply;

    // A client that gave up waiting may send a call again although it worked the first time.
    if (request.base && request.how != How::check)
        for (auto& d : done)
            if (d.script == request.script && d.base == *request.base)
                return Error { "nothing applied: you have already sent this, and it is " + (d.revision > 0 ? "r" + std::to_string (d.revision) : std::string ("a proposal"))
                               + ". To do it once more, read the plan and give the new base" };

    const auto result = c.host.edit (request);
    if (! result)
        return Error { std::string (request.how == How::propose ? "nothing proposed\n" : request.how == How::check ? "this would not work\n" : "nothing applied\n") + result.error().message };

    if (request.base && request.how != How::check)
    {
        done.push_back ({ request.script, *request.base, result->revision });
        if (done.size() > 20) done.erase (done.begin());
    }

    const auto& changes = result->changes;
    const auto count = std::to_string (changes.size()) + (changes.size() == 1 ? " change" : " changes");
    std::string text = result->revision > 0 && request.how == How::apply ? "ok, " + count + ": "
                     : request.how == How::check ? "checked, nothing applied. It would make " + count + ": "
                     : refOf ('p', result->proposal) + (mustPropose && mode != "propose" ? " proposed instead, since the human has to approve what you do. " : " proposed. ")
                           + "Nothing changes until the human accepts it; that would make " + count + ": ";

    std::vector<std::string> shown;
    for (std::size_t i = 0; i < std::min<std::size_t> (12, changes.size()); ++i) shown.push_back (oneLine (changes[i], 160));
    if (changes.size() > shown.size()) shown.push_back ("and " + std::to_string (changes.size() - shown.size()) + " more");
    text += joined (shown, "; ");

    for (std::size_t i = 0; i < std::min<std::size_t> (8, result->notices.size()); ++i) text += "\nnote: " + oneLine (result->notices[i]);

    if (request.base)
    {
        std::vector<std::string> others;
        for (auto& r : c.state->history)
            if (r.number > *request.base && r.author != c.by.name) others.push_back ("r" + std::to_string (r.number) + " by " + oneLine (r.author, 40) + " " + foreign (r.label));
        if (! others.empty()) text += "\nothers since r" + std::to_string (*request.base) + ": " + shortened (joined (others), 600);
    }

    return Answer { text };
}
}
