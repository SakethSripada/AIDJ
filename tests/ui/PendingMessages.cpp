#include "PendingMessages.h"

#ifdef __APPLE__
#include <CoreFoundation/CoreFoundation.h>

void spritz::test::handlePendingMessages()
{
    while (CFRunLoopRunInMode (kCFRunLoopDefaultMode, 0, true) == kCFRunLoopRunHandledSource) {}
}
#else
namespace juce::detail { bool dispatchNextMessageOnSystemQueue (bool returnIfNoPendingMessages); }

void spritz::test::handlePendingMessages()
{
    while (juce::detail::dispatchNextMessageOnSystemQueue (true)) {}
}
#endif
