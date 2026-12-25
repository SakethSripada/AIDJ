#include "Controller.h"
#include <algorithm>

/** The effect sections of a Controller, which play one effect at a time on the decks that are chosen. */
namespace spritz::midi
{
/** Those that the section can choose, or all if it can't. */
std::array<bool, 4> Controller::decksOfEffects() const
{
    std::array<bool, 4> result {};
    for (auto& c : map->controls)
        if (const auto d = c.action.does; c.place.kind == Place::Kind::none && (d == Does::effectDeck || d == Does::effectOnly || d == Does::effectWhile))
            result[(std::size_t) c.action.argument] = true;

    if (result == std::array<bool, 4> {}) result.fill (true);
    return result;
}

bool Controller::isHeard (const Effects& e) const
{
    for (int d = 0; d < 4; ++d)
        if (e.decks[(std::size_t) d] && desk.value (engine::fxAmount (d, e.which)) > 0.001f)
            return true;

    return false;
}

void Controller::changeEffect (int deck, const std::function<void (Effects&)>& change)
{
    auto& e = effectsOf (deck);
    const auto before = e;
    change (e);

    for (int d = 0; d < 4; ++d)
    {
        const bool was = before.isOn && before.decks[(std::size_t) d], is = e.isOn && e.decks[(std::size_t) d];
        if (was && (! is || before.which != e.which))
        {
            const auto old = engine::fxAmount (d, before.which);
            desk.set (old, 0);
            desk.letGo (old);
        }
        if (is && (! was || before.which != e.which || before.amount != e.amount))
            desk.set (engine::fxAmount (d, e.which), e.amount);
    }
}

void Controller::changeEffects (int deck, const std::function<void (Effects&)>& change)
{
    for (int d = deck; d < (deck < 0 ? 4 : deck + 1); ++d) changeEffect (d, change);
}

void Controller::changeLength (int deck, float factor)
{
    auto& e = effectsOf (deck);
    const auto param = engine::fxSetting (0, e.which, 0);
    const auto& info = engine::infoFor (param);
    if (info.unit != engine::ParamInfo::Unit::beats) return;

    for (int d = 0; d < 4; ++d)
        if (e.decks[(std::size_t) d])
        {
            const auto id = engine::fxSetting (d, e.which, 0);
            desk.set (id, std::clamp (desk.value (id) * factor, info.min, info.max));
        }
}
}
