#pragma once

#include <string>

namespace spritz::analysis
{
/** Names the sound in a file: 32 hexadecimal digits that stay the same when the file is moved or renamed, and in most
    formats also when its tags or cover are changed. Empty if it can't be read. */
std::string contentKey (const std::string& file);
}
