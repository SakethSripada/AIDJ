#pragma once

#include <cstdint>

namespace spritz::devices
{
/** Nanoseconds of the clock that std::chrono::steady_clock shows. */
std::uint64_t steadyNow() noexcept;

/** The same, but it also counts while the computer sleeps. */
std::uint64_t nowWithSleep() noexcept;

/** The time that the system gave for a block, which is on a clock of its own, as one of steadyNow(). */
std::uint64_t steadyFromHost (std::uint64_t hostNs) noexcept;
}
