#include "SessionImpl.h"
#include "session/plan/Merge.h"
#include <algorithm>

namespace spritz::session
{
namespace
{
std::string joined (const std::vector<std::string>& names)
{
    std::string text;
    for (std::size_t i = 0; i < std::min<std::size_t> (names.size(), 6); ++i) text += (i == 0 ? "" : ", ") + names[i];
    return names.size() > 6 ? text + " and more" : text;
}
}

/** Takes one change out of the plan, or puts it back in, and leaves alone what others have done since. */
Status Session::Impl::takeBack (const History::Entry& entry, bool again, const Actor& by)
{
    const auto name = "r" + std::to_string (entry.info.number);
    const auto& base = again ? *entry.before : *entry.after;
    const auto& wanted = again ? *entry.after : *entry.before;

    // Also where a later change has happened to bring the same value back: whoever made it counts on it.
    const auto standing = history.standingAfter (entry.info.number);
    const auto refuse = [&] (const std::vector<std::string>& conflicts)
    {
        const auto who = standing.names.empty() ? "" : " (" + standing.names + ")";
        return Error { name + " can't be taken " + (again ? "up again" : "back") + ", since " + joined (conflicts) + " has been changed after it" + who + "; undo that first, or change it by hand" };
    };
    if (const auto both = control::collisions (control::changesBetween (base, wanted), standing.changes); ! again && ! both.empty()) return refuse (both);

    std::set<std::string> isOver;                           // has been heard, so it stays as it is
    Merged merged;

    for (;;)
    {
        merged = merge (base, wanted, *now.plan, isOver);
        if (! merged.conflicts.empty()) return refuse (merged.conflicts);

        tidy (merged.plan, stage.tracks());
        if (! stage.isRunning()) break;

        const auto before = isOver.size();
        for (auto& late : control::tooLate (*now.plan, merged.plan, *now.timeline, stage.beatAt (stage.fence()))) isOver.insert (late.object);
        if (isOver.size() == before) break;
    }

    if (areSame (merged.plan, *now.plan))
        return Error { isOver.empty() ? "the plan is already as it was " + std::string (again ? "after " : "before ") + name : "what " + name + " changed has been played by now" };
    if (const auto loading = checkLoading (merged.plan); ! loading) return loading;

    auto label = (again ? "Redo " : "Undo ") + entry.info.label;
    if (! isOver.empty()) label += ", as far as it hasn't been played";
    Revision r;
    r.author = by.name;
    r.label = std::move (label);
    if (! again) r.undoes = entry.info.number;

    const int number = entry.info.number;                   // the entry may go when a new one comes
    if (const auto done = commit (std::move (merged.plan), std::move (r), nullptr, again); ! done) return done;
    again ? history.noteRedone (number) : history.noteTakenBack (number);
    return Ok {};
}

Status Session::Impl::undo (const Actor& by)
{
    if (const auto allowed = mustBe (by, Permission::perform, "undo"); ! allowed) return allowed;
    const Change change (*this);
    const auto* entry = history.undoable (by);
    if (entry == nullptr) return Error { by.isPerson ? "there is nothing to undo" : "there is nothing of yours to undo; the changes of others are theirs" };
    return takeBack (*entry, false, by);
}

Status Session::Impl::redo (const Actor& by)
{
    if (const auto allowed = mustBe (by, Permission::perform, "redo"); ! allowed) return allowed;
    const Change change (*this);
    const auto* entry = history.redoable (by);
    if (entry == nullptr) return Error { "there is nothing to do again" };
    return takeBack (*entry, true, by);
}
}
