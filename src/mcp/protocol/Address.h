#pragma once

#include <string>

namespace spritz::mcp
{
/** Where this user's Spritz DJ listens unless told otherwise: a socket's path or a pipe's name.
    The environment variable SPRITZ_DJ_SOCKET overrides it. */
std::string defaultAddress();
}
