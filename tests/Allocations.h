#pragma once

#include <functional>

namespace aidj::test
{
/** How often this takes or gives back memory, on this thread. */
int allocationsIn (const std::function<void()>&);
}
