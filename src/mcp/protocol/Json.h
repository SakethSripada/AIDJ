#pragma once

#include <nlohmann/json.hpp>
#include <string>
#include <string_view>

namespace spritz::mcp
{
/** Keeps the order that members were written in, so tool lists are the same every time. */
using Json = nlohmann::ordered_json;

/** Strict JSON. The result is "discarded" if it isn't that, or if it is nested deeper than any
    message here needs to be: copying and printing recurse, so depth has to have a limit. */
inline Json parse (std::string_view text)
{
    bool isTooDeep = false;
    auto json = Json::parse (text, [&] (int depth, Json::parse_event_t, Json&) { isTooDeep = isTooDeep || depth > 32; return ! isTooDeep; }, false);
    return isTooDeep ? Json (Json::value_t::discarded) : json;
}

/** On one line. Text that isn't valid UTF-8, which a project file may hold, is replaced rather than refused. */
inline std::string print (const Json& json)
{
    return json.dump (-1, ' ', false, Json::error_handler_t::replace);
}
}
