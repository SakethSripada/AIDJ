#pragma once

#include <string_view>
#include <utility>
#include <vector>

namespace spritz::midi
{
/** The files of assets/controllers with their names, as they were when the program was built. */
std::vector<std::pair<std::string_view, std::string_view>> builtInMappings();
}
