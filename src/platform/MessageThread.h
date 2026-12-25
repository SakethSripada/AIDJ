#pragma once

#include <juce_events/juce_events.h>

#if JUCE_MAC
namespace juce { extern void initialiseNSApplication(); }
#endif

namespace spritz
{
/** Makes this thread JUCE's message thread, in programs that aren't JUCE applications. */
class MessageThread
{
public:
    MessageThread()
    {
       #if JUCE_MAC
        // JUCE does this only for its own applications. Without it runDispatchLoop returns at once.
        juce::initialiseNSApplication();
       #endif
    }

    /** Runs until something calls stopDispatchLoop. */
    void run()      { juce::MessageManager::getInstance()->runDispatchLoop(); }

private:
    juce::ScopedJuceInitialiser_GUI juce;
};
}
