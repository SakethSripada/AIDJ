#include "control/picture/MixPicture.h"
#include "control/script/PlanText.h"
#include "control/script/ScriptEdit.h"
#include "control/script/Statements.h"
#include "control/script/Values.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include <algorithm>
#include <cmath>

/** audition and suggest. Both render, so they run beside the other tools. */
namespace spritz::control
{
using critic::Finding;

namespace
{
/** One version of a mix: the plan as it is, or with a script. */
struct Version
{
    std::string name, script;
    plan::SetPlan plan;
    critic::Spot spot;
    std::optional<critic::Audition> heard {};
    std::string problem {};
};

/** Which mix of a plan 'x8' or 'i8' means, or which layer 'l3' is. After a script x8 may be another one, but i8 stays what it was. */
critic::Spot spotNamed (const plan::SetPlan& plan, const std::string& what)
{
    if (const auto id = (int) refNumber (what, 'l'); plan.layer (id) != nullptr) return { 0, id };
    if (const auto id = (int) refNumber (what, 'x'); plan.mix (id) != nullptr) return id;
    const auto* out = plan.mixOutOf ((int) refNumber (what, 'i'));
    return out != nullptr ? out->id : 0;
}

std::string nameOf (critic::Spot spot)      { return spot.layer != 0 ? refOf ('l', spot.layer) : refOf ('x', spot.mix); }

std::string lineOf (const Version& v)
{
    if (const auto* layer = v.plan.layer (v.spot.layer)) return refOf ('l', layer->id) + " t" + std::to_string (layer->track) + " over " + refOf ('i', layer->over) + "@" + plan::printBar (layer->atBar);
    return mixLine (*v.plan.mix (v.spot.mix));
}

std::string levelText (const Finding& f)
{
    return f.isIntended ? "intended" : f.level == Finding::Level::fault ? "FAULT" : f.level == Finding::Level::warning ? "warning" : "fine";
}

std::string cell (const Finding* f)
{
    if (f == nullptr) return "-";
    if (f->level == Finding::Level::fine) return "fine" + (f->text.empty() ? "" : " (" + oneLine (f->text, 60) + ")");
    return levelText (*f) + ": " + oneLine (f->text, 90);
}

std::string oneReport (const Version& v)
{
    std::string text = "score " + std::to_string ((int) std::lround (v.heard->report.score)) + " of 100, only for comparing versions";
    std::vector<std::string> fine;

    for (auto& f : v.heard->report.findings)
    {
        if (f.level == Finding::Level::fine) { fine.push_back (f.id + (f.text.empty() ? "" : " (" + oneLine (f.text, 60) + ")")); continue; }
        text += "\n" + levelText (f) + ": " + f.id + ", " + oneLine (f.text, 200) + (f.advice.empty() || f.isIntended ? "" : ". Try: " + oneLine (f.advice, 160));
    }

    if (! fine.empty()) text += "\nfine: " + joined (fine);

    const auto& energy = v.heard->report.energyPerBar;
    if (! energy.empty())
    {
        text += "\nenergy, every 4 bars from bar " + std::to_string ((int) std::lround (v.heard->firstBar) + 1) + ":";
        for (std::size_t i = 0; i < energy.size(); i += 4) text += " " + dsp::printNumber (energy[i], 0);
    }
    return text;
}

/** A line for each thing that was measured and a column for each version. */
std::string comparison (const std::vector<Version>& versions)
{
    std::string text;
    std::vector<std::string> ids;
    const Version* best = nullptr;

    text += "score:";
    for (auto& v : versions)
    {
        text += " | " + v.name + " " + (v.heard ? std::to_string ((int) std::lround (v.heard->report.score)) : "failed");
        if (! v.heard) continue;
        for (auto& f : v.heard->report.findings) if (std::find (ids.begin(), ids.end(), f.id) == ids.end()) ids.push_back (f.id);
        if (best == nullptr || (! v.heard->report.hasFault() && best->heard->report.hasFault())
             || (v.heard->report.hasFault() == best->heard->report.hasFault() && v.heard->report.score > best->heard->report.score)) best = &v;
    }

    for (auto& id : ids)
    {
        std::string line = "\n" + id + ":";
        bool isFineEverywhere = true;
        for (auto& v : versions)
        {
            if (! v.heard) continue;
            const auto& all = v.heard->report.findings;
            const auto found = std::find_if (all.begin(), all.end(), [&] (auto& f) { return f.id == id; });
            isFineEverywhere = isFineEverywhere && (found == all.end() || found->level == Finding::Level::fine);
            line += " | " + v.name + " " + cell (found != all.end() ? &*found : nullptr);
        }
        text += isFineEverywhere ? "\n" + id + ": fine in all" : line;
    }

    for (auto& v : versions) if (! v.heard) text += "\n" + v.name + " failed: " + oneLine (v.problem, 300);
    if (best == nullptr) return text;

    text += "\nbest: " + best->name;
    for (auto& f : best->heard->report.findings)
        if (f.level != Finding::Level::fine && ! f.isIntended && ! f.advice.empty()) { text += ". Still try: " + oneLine (f.advice, 160); break; }
    return text;
}
}

ToolReply auditionTool (const Call& c)
{
    if (c.state->plan == nullptr) return Error { "nothing is planned yet" };
    const auto& current = *c.state->plan;
    const auto what = std::string (dsp::trimmed (c.text ("what")));
    std::vector<Version> versions;

    if (const auto number = (int) refNumber (what, 'p'); number != 0)
    {
        const auto& all = c.state->proposals;
        const auto proposal = std::find_if (all.begin(), all.end(), [number] (auto& p) { return p.id == number; });
        if (proposal == all.end()) return Error { "there is no open proposal " + what };
        if (proposal->result == nullptr) return Error { what + " no longer fits the plan" };
        if (c.arguments.contains ("scripts") && ! c.arguments["scripts"].empty()) return Error { "scripts go with a mix, not with a proposal" };

        const auto& next = *proposal->result;
        const auto isOther = [&] (int item) { const auto *before = current.item (item), *after = next.item (item); return before == nullptr || after == nullptr || ! (*before == *after); };

        for (auto& m : next.mixes)
        {
            const auto* old = current.mix (m.id);
            if ((old == nullptr || ! (*old == m) || isOther (m.from) || isOther (m.to)) && versions.size() < 4) versions.push_back ({ refOf ('x', m.id), proposal->script, next, m.id });
        }
        for (auto& l : next.layers)
        {
            const auto* old = current.layer (l.id);
            if ((old == nullptr || ! (*old == l)) && versions.size() < 4) versions.push_back ({ refOf ('l', l.id), proposal->script, next, { 0, l.id } });
        }
        if (versions.empty()) return Error { what + " changes no mix or layer, so there is nothing to listen to" };
    }
    else
    {
        if (refNumber (what, 'x') == 0 && refNumber (what, 'i') == 0 && refNumber (what, 'l') == 0) return Error { "what must be a mix x8, the item i8 that it leaves, a layer l3, or a proposal p3" };
        const auto scripts = c.arguments.value ("scripts", mcp::Json::array());

        if (const auto spot = spotNamed (current, what)) versions.push_back ({ scripts.empty() ? nameOf (spot) : "now", "", current, spot });
        else if (scripts.empty()) return Error { "there is no " + foreign (what, 20) + "; plan shows what there is" };

        for (std::size_t i = 0; i < scripts.size(); ++i)
        {
            const std::string name (1, (char) ('A' + i));
            const auto script = scripts[i].get<std::string>();
            const auto edited = edit ({ current, c.host.tracks(), script, c.by.name, "" });
            if (! edited) return Error { "script " + name + ": " + edited.error().message };
            const auto spot = spotNamed (edited->plan, what);
            if (! spot) return Error { "after script " + name + " there is no " + foreign (what, 20) + " any more; name the item that the mix leaves, such as i8" };
            versions.push_back ({ name, script, edited->plan, spot });
        }
    }

    for (std::size_t i = 0; i < versions.size(); ++i)
    {
        auto& v = versions[i];
        auto heard = c.host.audition (v.spot, v.script, [&] (double part) { return c.keepGoing (((double) i + part) / (double) versions.size()); });
        if (heard)                          v.heard = std::move (*heard);
        else if (versions.size() == 1)      return heard.error();
        else                                v.problem = heard.error().message;
    }

    const auto& first = versions.front();
    Answer answer;
    answer.text = versions.size() == 1 ? lineOf (first) + "\n" + oneReport (first) : foreign (what, 20) + ", " + std::to_string (versions.size()) + " versions\n" + comparison (versions);

    if (c.arguments.value ("picture", versions.size() == 1))
        for (auto& v : versions)
            if (v.heard && v.spot.mix != 0)
            {
                v.heard->report.mix = v.spot.mix;
                answer.pictures.push_back (mixPicture (v.plan, *v.heard, c.host.tracks()));
                if (versions.size() > 1) answer.text += "\npicture " + std::to_string (answer.pictures.size()) + ": " + v.name;
            }

    std::erase (answer.pictures, "");
    return answer;
}

ToolReply suggestTool (const Call& c)
{
    const auto* plan = c.state->plan.get();
    const auto fromText = c.text ("from"), toText = c.text ("to");
    const auto* from = plan != nullptr ? plan->item ((int) refNumber (fromText, 'i')) : nullptr;
    if (from == nullptr) return Error { "from must be an item of the plan, such as i7, and " + foreign (fromText, 20) + " isn't" };

    TrackId to = 0;
    if (! toText.empty())
    {
        const auto track = trackFor (c, toText);
        if (! track) return Error { "to: " + track.error().message };
        to = (*track)->id;
        if (const auto item = (int) refNumber (toText, 'i'); item != 0)
            if (const auto* next = plan->after (from->id); next == nullptr || next->id != item)
                return Error { toText + " doesn't come right after " + fromText + ". Move it there first, or give its track: " + refOf ('t', to) };
    }

    const auto found = c.host.suggest (from->id, to, oneLine (c.text ("wish"), 200), c.number ("count").value_or (3), c.keepGoing);
    if (! found) return found.error();
    if (found->empty()) return Answer { "nothing good was found. Try another track, or 'echo out' and 'cut', which work between any two" };

    std::string text = "best first; send one as the script of edit";
    char name = 'A';
    for (auto& s : *found)
        text += std::string ("\n") + name++ + " " + std::to_string ((int) std::lround (s.score)) + " | " + onOneLine (s.script) + " | " + oneLine (s.text, 300);
    return Answer { text };
}
}
