#pragma once

#include "base/Result.h"
#include "mcp/protocol/Json.h"

namespace spritz::mcp
{
/** The tools in the form tools/list returns them. Every client sends this text to its model with
    each request, so it is short, and it names only what works. */
const Json& toolDefinitions();

/** Null if there is no such tool. */
const Json* findTool (std::string_view name);

/** What a model is told before it sees any tool. Some clients cut it after 512 characters. */
const char* instructions();

/** Checks the arguments of a call against the tool's schema. */
Status checkArguments (const Json& tool, const Json& arguments);

/** The scripts in the descriptions, for the test that runs them. */
extern const char* const editExample;
extern const char* const liveExample;
}
