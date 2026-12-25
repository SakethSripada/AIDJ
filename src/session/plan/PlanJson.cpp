#include "PlanJson.h"
#include <nlohmann/json.hpp>

/** The library's macros write both directions from one list of names, so they can't come apart. What is missing
    in a file keeps its default, so older journals can be read. */
namespace spritz::plan
{
NLOHMANN_JSON_SERIALIZE_ENUM (Curve::Shape, { { Curve::Shape::jump, "jump" }, { Curve::Shape::glide, "glide" }, { Curve::Shape::smooth, "smooth" }, { Curve::Shape::exponential, "exponential" } })
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Curve::Step, startBar, endBar, value, shape)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Curve, first, steps)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Lane, param, curve, isFromStyle)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Loop, bar, bars, times)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Skip, fromBar, toBar)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Item, id, track, inBar, outBar, loops, skips, semitones, gainDb, tempoRatio, keyLock, lanes, isAutomatic, author, why)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Layer, id, over, atBar, track, inBar, bars, stems, loops, semitones, gainDb, tempoRatio, lanes, author, why)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Hit, id, over, atBar, sample, gainDb, endsThere, author)
NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (Gesture, id, over, atBar, move, bars, amount, notes, author)

// By hand, since its tempo may be missing.
static void to_json (nlohmann::json& j, const Mix& m)
{
    j = { { "id", m.id }, { "from", m.from }, { "to", m.to }, { "atBar", m.atBar }, { "inBar", m.inBar }, { "bars", m.bars }, { "switchBar", m.switchBar },
          { "style", m.style }, { "outLanes", m.outLanes }, { "inLanes", m.inLanes }, { "author", m.author }, { "why", m.why }, { "intended", m.intended } };
    if (m.tempo) j["tempo"] = *m.tempo;
}

static void from_json (const nlohmann::json& j, Mix& m)
{
    const Mix usual;
    m.id = j.value ("id", 0);
    m.from = j.value ("from", 0);
    m.to = j.value ("to", 0);
    m.atBar = j.value ("atBar", usual.atBar);
    m.inBar = j.value ("inBar", usual.inBar);
    m.bars = j.value ("bars", usual.bars);
    m.switchBar = j.value ("switchBar", usual.switchBar);
    m.style = j.value ("style", "");
    m.outLanes = j.value ("outLanes", usual.outLanes);
    m.inLanes = j.value ("inLanes", usual.inLanes);
    m.author = j.value ("author", "");
    m.why = j.value ("why", "");
    m.intended = j.value ("intended", usual.intended);
    if (j.contains ("tempo")) m.tempo = j.at ("tempo").get<Curve>();
}

NLOHMANN_DEFINE_TYPE_NON_INTRUSIVE_WITH_DEFAULT (SetPlan, startBpm, items, mixes, layers, hits, gestures, nextId, goal)
}

namespace spritz::session
{
nlohmann::json toJson (const plan::SetPlan& plan)       { return plan; }

std::optional<plan::SetPlan> planFromJson (const nlohmann::json& j)
{
    try { return j.get<plan::SetPlan>(); }
    catch (const nlohmann::json::exception&) { return {}; }
}
}
