#pragma once

#include "session/Session.h"

namespace spritz::host
{
/** Where the library, the cache and the models are: the folder of the application, unless SPRITZ_DJ_HOME or `wanted`
    names another. Made if it isn't there. */
Result<std::string> homeFolder (const std::string& wanted);

/** `program` is argv[0], to find the samples that lie beside it. */
session::Options optionsFor (const std::string& home, const std::string& program);

std::string join (const std::string& folder, const std::string& name);
}
