#include "History.h"
#include <algorithm>

namespace spritz::session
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

namespace
{
/** Everybody once, with their latest revision. */
std::string namesOf (const std::vector<std::pair<std::string, int>>& authors)
{
    std::string text;
    for (auto& [name, number] : authors) text += (text.empty() ? "" : ", ") + name + " in r" + std::to_string (number);
    return text;
}

void note (std::vector<std::pair<std::string, int>>& authors, const Revision& r)
{
    const auto found = std::find_if (authors.begin(), authors.end(), [&] (auto& a) { return a.first == r.author; });
    if (found != authors.end()) found->second = r.number;
    else authors.push_back ({ r.author, r.number });
}
}

History::Others History::standingAfter (int revision) const
{
    Others others;
    std::vector<std::pair<std::string, int>> authors;

    for (const auto& e : entries)
    {
        if (e.info.number <= revision || e.info.undoes != 0 || e.isTakenBack || isAutopilot (e.info) || e.after == nullptr) continue;
        const auto changes = control::changesBetween (*e.before, *e.after);
        others.changes.insert (others.changes.end(), changes.begin(), changes.end());
        note (authors, e.info);
    }

    others.names = namesOf (authors);
    return others;
}

Result<History::Others> History::since (int revision, const std::string& reader) const
{
    Others others;
    if (revision >= last()) return others;
    std::vector<std::pair<std::string, int>> authors;

    for (const auto& e : entries)
    {
        if (e.info.number <= revision || e.info.author == reader || isAutopilot (e.info)) continue;
        if (e.after == nullptr) return Error { "r" + std::to_string (revision) + " is too long ago; read the plan again and use the base that it prints" };

        const auto changes = control::changesBetween (*e.before, *e.after);
        others.changes.insert (others.changes.end(), changes.begin(), changes.end());
        note (authors, e.info);
    }

    others.names = namesOf (authors);
    const bool isKnown = ! entries.empty() && revision >= entries.front().info.number - 1;
    if (! isKnown) return Error { "r" + std::to_string (revision) + " is too long ago; read the plan again and use the base that it prints" };
    return others;
}
}
