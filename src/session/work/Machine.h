#pragma once

#include <cstdint>

/** The few things about the computer that C++ has no words for. */
namespace spritz::session
{
/** Of all memory that is built in, or 8 GB if the system doesn't say. */
std::int64_t memoryBytes();

/** The calling thread gives way to everything that is more urgent, from now on. */
void lowerPriority();
}
