#include "History.h"
#include <algorithm>

namespace aidj::session
{
namespace
{
bool isAutopilot (const Revision& r)            { return r.author == "autopilot"; }
}

const Revision& History::add (Revision r, PlanRef before, PlanRef after, bool isRedo)
{
    r.number = last() + 1;

    if (r.undoes == 0 && ! isRedo)
        for (const auto& e : entries)
            if (e.info.undoes != 0 && e.info.author == r.author)
                if (auto* original = find (e.info.undoes)) original->isFinal = true;

    entries.push_back ({ std::move (r), std::move (before), std::move (after) });
    if (entries.size() > most) entries.pop_front();
    return entries.back().info;
}

void History::remember (const Revision& r)
{
    if (r.number <= last()) return;
    entries.push_back ({ r, nullptr, nullptr });
    if (entries.size() > most) entries.pop_front();
}

std::vector<Revision> History::latest (std::size_t count) const
{
    std::vector<Revision> result;
    for (auto i = entries.size() - std::min (count, entries.size()); i < entries.size(); ++i) result.push_back (entries[i].info);
    return result;
}

History::Entry* History::find (int number)
{
    const auto found = std::find_if (entries.begin(), entries.end(), [number] (auto& e) { return e.info.number == number; });
    return found == entries.end() ? nullptr : &*found;
}

const History::Entry* History::undoable (const Actor& by) const
{
    const auto found = std::find_if (entries.rbegin(), entries.rend(), [&] (auto& e)
    {
        return e.info.undoes == 0 && ! e.isTakenBack && e.before != nullptr && (e.info.author == by.name || (by.isPerson && ! isAutopilot (e.info)));
    });
    return found == entries.rend() ? nullptr : &*found;
}

const History::Entry* History::redoable (const Actor& by) const
{
    // What was taken back last comes back first.
    for (auto e = entries.rbegin(); e != entries.rend(); ++e)
    {
        if (e->info.undoes == 0 || (e->info.author != by.name && ! by.isPerson)) continue;
        const auto* original = find (e->info.undoes);
        if (original != nullptr && original->isTakenBack && ! original->isFinal) return original;
    }
    return nullptr;
}

void History::noteTakenBack (int number)         { if (auto* e = find (number)) e->isTakenBack = true; }
void History::noteRedone (int number)            { if (auto* e = find (number)) e->isFinal = true; }

Result<History::Others> History::since (int revision, const std::string& reader) const
{
    Others others;
    if (revision >= last()) return others;

    for (const auto& e : entries)
    {
        if (e.info.number <= revision || e.info.author == reader || isAutopilot (e.info)) continue;
        if (e.after == nullptr) return Error { "r" + std::to_string (revision) + " is too long ago; read the plan again and use the base that it prints" };

        const auto changes = control::changesBetween (*e.before, *e.after);
        others.changes.insert (others.changes.end(), changes.begin(), changes.end());
        others.names += (others.names.empty() ? "" : ", ") + e.info.author + " in r" + std::to_string (e.info.number);
    }

    const bool isKnown = ! entries.empty() && revision >= entries.front().info.number - 1;
    if (! isKnown) return Error { "r" + std::to_string (revision) + " is too long ago; read the plan again and use the base that it prints" };
    return others;
}
}
