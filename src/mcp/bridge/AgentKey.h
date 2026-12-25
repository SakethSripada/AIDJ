#pragma once

#include <string>

namespace spritz::mcp
{
/** A random value that stays the same for each name given with --as, kept in a file that only this user can
    read. By it the application recognizes an agent that a person has already decided about. It is empty if
    no file can be kept, and then the agent is a stranger each time.

    Any program of the same user can read it, so it tells agents apart but doesn't keep out malware. */
std::string agentKey (const std::string& name, const std::string& folder);

/** Where the keys are: in the user's settings folder, or in SPRITZ_DJ_AGENT_KEYS. */
std::string agentKeyFolder();
}
