#include "platform/MessageThread.h"
#include <catch2/catch_session.hpp>

// Components need a JUCE message manager on the main thread.
int main (int argc, char* argv[])
{
    const spritz::MessageThread messageThread;
    return Catch::Session().run (argc, argv);
}
