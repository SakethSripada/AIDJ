#include "StaysAwake.h"
#include <juce_core/juce_core.h>

#if JUCE_MAC
 #include <IOKit/pwr_mgt/IOPMLib.h>
#elif JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
#else
 #include <unistd.h>
#endif

namespace spritz::devices
{
#if JUCE_MAC
struct StaysAwake::Hold
{
    Hold()
    {
        IOPMAssertionCreateWithName (kIOPMAssertionTypePreventUserIdleDisplaySleep, kIOPMAssertionLevelOn, CFSTR ("Music is playing"), &screen);
        IOPMAssertionCreateWithName (kIOPMAssertionTypePreventUserIdleSystemSleep, kIOPMAssertionLevelOn, CFSTR ("Music is playing"), &system);
    }

    ~Hold()
    {
        for (const auto id : { screen, system }) if (id != kIOPMNullAssertionID) IOPMAssertionRelease (id);
    }

    IOPMAssertionID screen = kIOPMNullAssertionID, system = kIOPMNullAssertionID;
};
#elif JUCE_WINDOWS
struct StaysAwake::Hold                         // belongs to the thread, so it is always the message thread
{
    Hold()      { SetThreadExecutionState (ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED); }
    ~Hold()     { SetThreadExecutionState (ES_CONTINUOUS); }
};
#else
/** systemd's own program holds the lock for as long as it runs, which is until this one ends in whatever way.
    Systems without it have no such lock to ask for. */
struct StaysAwake::Hold
{
    Hold()      { process.start (juce::StringArray { "systemd-inhibit", "--what=idle:sleep", "--who=Spritz DJ", "--why=Music is playing", "tail", "-f", "/dev/null", "--pid=" + juce::String (getpid()) }, 0); }
    ~Hold()     { process.kill(); }
    juce::ChildProcess process;
};
#endif

StaysAwake::StaysAwake() = default;
StaysAwake::~StaysAwake() = default;

void StaysAwake::update (bool isNeeded, double seconds)
{
    if (isNeeded) neededAt = seconds;
    const bool holds = seconds - neededAt < patience;
    if (holds && hold == nullptr) hold = std::make_unique<Hold>();
    if (! holds) hold.reset();
}
}
