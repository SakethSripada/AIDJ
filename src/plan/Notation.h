#pragma once

#include "base/Result.h"
#include "plan/SetPlan.h"
#include <string>
#include <string_view>

/** Plans as short text, for agents and people. Bars count from 1 here.

        x7 i7@97 > i8@1 len=32 switch=17 style='bass swap'
        out.low = 0 17:off
        in.vol  = off 1-9:0~s
        out.echo = 0% 29-33:60%

    A curve is a first value and then `bar:value` to jump or `bar-bar:value` to glide, reaching the value at
    the second bar. ~s starts and ends slowly, ~exp bends the other way. 17.3 is the third beat of bar 17. */
namespace aidj::plan
{
/** `param` decides how values are read: decibels or `off` for gains, Hz, %, st, beats. */
Result<Curve> parseCurve (std::string_view text, const engine::ParamInfo& param);
std::string print (const Curve&, const engine::ParamInfo& param);

Result<double> parseBar (std::string_view);     // "17.3" to 16.5
std::string printBar (double);

/** What agents call a parameter: "vol" for the fader, "filter" for whichever of the two filters fits. */
std::optional<engine::ParamId> findParam (std::string_view name);
std::string_view printedName (engine::ParamId);
}
