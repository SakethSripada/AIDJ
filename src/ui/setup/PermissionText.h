#pragma once

#include "session/Session.h"
#include <array>

namespace aidj::ui
{
/** What an agent may do, from least to most, in the words that a person chooses from. */
struct PermissionText { session::Permission permission; const char *name, *meaning; };

inline constexpr std::array<PermissionText, 4> permissionTexts
{{
    { session::Permission::observe, "Watch", "It sees the set and the library, and changes nothing" },
    { session::Permission::suggest, "Suggest", "Its changes wait until you accept them" },
    { session::Permission::perform, "Perform", "It plans and plays the set. You can take over at any time" },
    { session::Permission::full, "Everything", "It can also touch the decks live, record, and use folders that you open for it" }
}};
}
