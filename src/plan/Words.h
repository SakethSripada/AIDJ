#pragma once

#include "base/Result.h"
#include "engine/Parameters.h"
#include <string>
#include <string_view>

/** Single words of the notation: values with their units. */
namespace spritz::plan
{
Result<float> parseValue (std::string_view word, const engine::ParamInfo&);

/** As short as possible while reading it gives the same value, or at most four decimals. */
std::string printValue (float, const engine::ParamInfo&);

/** For "did you mean"; empty if nothing is close. */
std::string nearestLaneName (std::string_view);
}
