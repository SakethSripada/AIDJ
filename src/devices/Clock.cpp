#include "Clock.h"
#include <chrono>
#include <juce_core/juce_core.h>

#if JUCE_MAC
 #include <mach/mach_time.h>
#elif JUCE_LINUX
 #include <ctime>
#endif

namespace spritz::devices
{
std::uint64_t steadyNow() noexcept
{
    return (std::uint64_t) std::chrono::duration_cast<std::chrono::nanoseconds> (std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::uint64_t nowWithSleep() noexcept
{
   #if JUCE_MAC
    static const auto scale = [] { mach_timebase_info_data_t t {}; mach_timebase_info (&t); return (double) t.numer / t.denom; }();
    return (std::uint64_t) ((double) mach_continuous_time() * scale);
   #elif JUCE_LINUX
    timespec t {};
    clock_gettime (CLOCK_BOOTTIME, &t);
    return (std::uint64_t) t.tv_sec * 1000000000u + (std::uint64_t) t.tv_nsec;
   #else
    return steadyNow();                         // on Windows that one goes on during sleep
   #endif
}

std::uint64_t steadyFromHost (std::uint64_t hostNs) noexcept
{
    // JUCE's ticks are on the clock from which its audio devices take their times.
    const double host = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks()) * 1.0e9;
    const double ahead = (double) hostNs - host;
    const bool isPlausible = ahead > -1.0e9 && ahead < 1.0e9;
    return steadyNow() + (std::uint64_t) (isPlausible && ahead > 0 ? ahead : 0.0);
}
}
