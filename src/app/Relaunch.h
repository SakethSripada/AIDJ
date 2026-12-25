#pragma once

namespace spritz::app
{
/** Given to a program that takes the place of one that has crashed. */
inline constexpr const char* afterCrash = "--after-crash";

/** From now on a crash starts the program again. The new one opens the last set and waits for somebody to press
    Continue. A program that crashes within its first half minute isn't started again, or it would go on forever. */
void relaunchAfterCrash();
}
