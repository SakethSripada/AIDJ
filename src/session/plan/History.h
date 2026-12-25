#pragma once

#include "control/script/Changes.h"
#include "session/Session.h"
#include <deque>

namespace spritz::session
{
/** The plan after every change, with who made it and why. */
class History
{
public:
    using PlanRef = std::shared_ptr<const plan::SetPlan>;

    struct Entry
    {
        Revision info;
        PlanRef before, after;                  // null for what is only remembered from an earlier run
        bool isTakenBack = false;
        bool isFinal = false;                   // taken back, and redo() doesn't bring it back any more
    };

    /** Numbers it. Something new ends what its author could have redone, unless it is a redo itself. */
    const Revision& add (Revision, PlanRef before, PlanRef after, bool isRedo = false);
    /** From an earlier run: for reading, not for taking back. */
    void remember (const Revision&);

    int last() const                            { return entries.empty() ? first : entries.back().info.number; }
    const std::deque<Entry>& all() const        { return entries; }
    std::vector<Revision> latest (std::size_t most) const;

    /** What undo() takes back for somebody: their latest change, or anybody's for a person. */
    const Entry* undoable (const Actor&) const;
    const Entry* redoable (const Actor&) const;
    void noteTakenBack (int number);
    void noteRedone (int number);

    /** What others have changed after a revision, and in which ones. What the autopilot does counts for
        nobody, since anyone may replace it. An error if that is too long ago to know. */
    struct Others { std::vector<control::Change> changes; std::string names; };
    Others standingAfter (int revision) const;             // what of it hasn't been taken back
    Result<Others> since (int revision, const std::string& reader) const;

private:
    static constexpr std::size_t most = 1200;             // taking back adds entries, too

    std::deque<Entry> entries;
    int first = 0;

    Entry* find (int number);
    const Entry* find (int number) const        { return const_cast<History*> (this)->find (number); }
};
}
