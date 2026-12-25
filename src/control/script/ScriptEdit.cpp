#include "ScriptEdit.h"
#include "control/script/PlanEditor.h"

namespace spritz::control
{
Result<EditedPlan> edit (const ScriptEdit& e)
{
    const auto statements = parseStatements (e.script);
    if (! statements) return statements.error();
    if (statements->empty()) return Error { "the script is empty" };

    PlanEditor editor (e.current, e.tracks, e.author, e.why);
    if (const auto status = editor.run (*statements); ! status) return status.error();

    EditedPlan result { editor.plan(), {}, editor.notices() };
    if (e.timeline != nullptr && e.shiftIfLate)
        shiftLateMixes (e.current, result.plan, *e.timeline, e.tracks, e.fenceBeat, result.notices);

    result.changes = changesBetween (e.current, result.plan);

    if (const auto both = collisions (result.changes, e.byOthers); ! both.empty())
    {
        std::string names;
        for (auto& name : both) names += (names.empty() ? "" : ", ") + name;
        return Error { "since you read the plan, " + (e.others.empty() ? "somebody else" : e.others) + " has changed the same: " + names + ". Now: " + listChanges (e.byOthers) };
    }

    if (e.timeline != nullptr)
    {
        std::vector<std::string> problems;
        for (auto& late : tooLate (e.current, result.plan, *e.timeline, e.fenceBeat))
            problems.push_back (explain (late, result.plan, *e.timeline, e.tracks, e.fenceBeat));
        if (! problems.empty()) return Error { joinProblems (problems) };
    }

    return result;
}
}
