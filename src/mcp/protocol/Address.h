#pragma once

#include <string>

namespace aidj::mcp
{
/** Where this user's AIDJ listens unless told otherwise: a socket's path or a pipe's name.
    The environment variable AIDJ_SOCKET overrides it. */
std::string defaultAddress();
}
