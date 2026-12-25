#include "Controllers.h"
#include <algorithm>
#include <utility>

namespace spritz::midi
{
Controllers::Controllers (Desk& d, std::string folder) : desk (d), mappings (std::move (folder)) {}

std::array<int, 2> Controllers::decksFor (const std::string& id, const Mapping& m) const
{
    if (const auto before = lastDecks.find (id); before != lastDecks.end()) return before->second;

    // The second of two that are the same is there for the other two decks.
    const bool isSecond = std::any_of (units.begin(), units.end(), [&] (auto& u)
                                       { return u.first != id && u.second.controller && u.second.controller->mapping().name == m.name
                                             && u.second.controller->deckOf (0) == 0; });
    return isSecond ? std::array { 2, 3 } : std::array { 0, 1 };
}

void Controllers::plugIn (const std::string& id, Unit& unit)
{
    const auto& mapping = mappings.find (unit.name).mapping;
    const auto decks = decksFor (id, *mapping);
    unit.controller.reset();
    unit.controller = std::make_unique<Controller> (mapping, desk, decks);
}

void Controllers::connect (const std::string& id, const std::string& name)
{
    const std::lock_guard lock (mutex);
    auto& unit = units[id];
    unit.name = name;
    plugIn (id, unit);
}

void Controllers::disconnect (const std::string& id)
{
    const std::lock_guard lock (mutex);
    const auto found = units.find (id);
    if (found == units.end()) return;

    auto& c = *found->second.controller;
    lastDecks[id] = { c.deckOf (0), c.deckOf (1) };
    c.releaseAll();
    units.erase (found);
    if (learnsFrom == id) learnsFrom.clear();
}

void Controllers::receive (const std::string& id, std::span<const std::uint8_t> bytes, double now)
{
    Message m;
    if (! Message::read (bytes.data(), bytes.size(), m)) return;

    const std::lock_guard lock (mutex);
    if (learnsFrom == id)
    {
        learner.hear (m, now);
        return;
    }

    if (const auto found = units.find (id); found != units.end()) found->second.controller->receive (m, now);
}

bool Controllers::tick (double now)
{
    const std::lock_guard lock (mutex);
    bool isBusy = false;
    for (auto& [id, unit] : units)
    {
        unit.controller->tick (now);
        isBusy |= unit.controller->isBusy() || ! unit.controller->isDrained();
    }
    return isBusy;
}

std::vector<Bytes> Controllers::output (const std::string& id, double now)
{
    const std::lock_guard lock (mutex);
    const auto found = units.find (id);
    return found == units.end() ? std::vector<Bytes> {} : found->second.controller->output (now);
}

void Controllers::finish()
{
    const std::lock_guard lock (mutex);
    for (auto& [id, unit] : units) unit.controller->finish();
}

bool Controllers::isDrained() const
{
    const std::lock_guard lock (mutex);
    return std::all_of (units.begin(), units.end(), [] (auto& u) { return u.second.controller->isDrained(); });
}

void Controllers::refresh()
{
    const std::lock_guard lock (mutex);
    for (auto& [id, unit] : units) unit.controller->refresh();
}

//==============================================================================
std::vector<Controllers::Device> Controllers::devices() const
{
    const std::lock_guard lock (mutex);
    std::vector<Device> result;
    for (auto& [id, unit] : units)
    {
        const auto& m = unit.controller->mapping();
        result.push_back ({ id, unit.name, m.name, m.tested, m.notes, m.ports.empty(), mappings.find (unit.name).isOwn,
                            { unit.controller->deckOf (0), unit.controller->deckOf (1) } });
    }
    return result;
}

std::vector<Controller::Ghost> Controllers::ghosts() const
{
    const std::lock_guard lock (mutex);
    std::vector<Controller::Ghost> result;
    for (auto& [id, unit] : units)
        for (auto& g : unit.controller->ghosts()) result.push_back (g);
    return result;
}

std::vector<std::string> Controllers::problems() const
{
    const std::lock_guard lock (mutex);
    return mappings.problems();
}

void Controllers::startLearning (const std::string& id)
{
    const std::lock_guard lock (mutex);
    const auto found = units.find (id);
    if (found == units.end()) return;

    found->second.controller->releaseAll();
    learnsFrom = id;
    learner.reset();
}

std::optional<Learned> Controllers::learned (double now) const
{
    const std::lock_guard lock (mutex);
    return learnsFrom.empty() ? std::nullopt : learner.result (now);
}

void Controllers::learnAgain()
{
    const std::lock_guard lock (mutex);
    learner.reset();
}

void Controllers::stopLearning()
{
    const std::lock_guard lock (mutex);
    learnsFrom.clear();
}

Status Controllers::assign (const Learned& l, const Action& a, const std::string& deck)
{
    const std::lock_guard lock (mutex);
    const auto unit = units.find (learnsFrom);
    if (unit == units.end()) return Error { "The controller isn't connected anymore." };

    auto control = controlFor (l, a, deck);
    if (! control) return control.error();

    auto changed = withControl (mappings.find (unit->second.name).json, *control, unit->second.name);
    if (! changed) return changed.error();

    // The sensor on top of a wheel belongs to it.
    if (l.touch && a.does == Does::wheel)
    {
        Learned top;
        top.at = *l.touch;
        Action touch;
        touch.does = Does::wheelTouch;
        control = controlFor (top, touch, deck);
        if (! control) return control.error();
        changed = withControl (*changed, *control, unit->second.name);
        if (! changed) return changed.error();
    }

    const auto saved = mappings.save (*changed);
    if (saved) renew();
    return saved;
}

std::string Controllers::mappingOf (const std::string& id) const
{
    const std::lock_guard lock (mutex);
    const auto unit = units.find (id);
    return unit == units.end() ? std::string {} : mappings.find (unit->second.name).json;
}

Status Controllers::changeMapping (const std::string& json)
{
    const std::lock_guard lock (mutex);
    const auto saved = mappings.save (json);
    if (saved) renew();
    return saved;
}

Status Controllers::restoreMapping (const std::string& name)
{
    const std::lock_guard lock (mutex);
    const auto restored = mappings.restore (name);
    if (restored) renew();
    return restored;
}

void Controllers::renew()
{
    for (auto& [id, unit] : units)
    {
        auto& c = *unit.controller;
        if (&c.mapping() == mappings.find (unit.name).mapping.get()) continue;
        lastDecks[id] = { c.deckOf (0), c.deckOf (1) };
        plugIn (id, unit);
    }
}
}
