#pragma once

namespace aidj::test
{
/** Handles the messages that wait. JUCE runs a message loop once or not at all, but slices and samples arrive as messages. */
void handlePendingMessages();
}
