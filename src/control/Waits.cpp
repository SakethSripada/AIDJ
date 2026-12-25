#include "Waits.h"
#include "control/Format.h"
#include "control/script/Changes.h"
#include "control/script/MixPlaces.h"
#include "control/script/Statements.h"
#include "control/script/Values.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include <algorithm>

namespace spritz::control
{
using session::LogEntry;

Result<WaitFor> WaitFor::parse (std::string_view text, const session::State& state, const TrackSource& tracks)
{
    WaitFor w;
    const std::vector<std::pair<std::string, bool WaitFor::*>> words {
        { "mix", &WaitFor::mix }, { "item", &WaitFor::item }, { "human", &WaitFor::human }, { "request", &WaitFor::request },
        { "problem", &WaitFor::problem }, { "proposal", &WaitFor::proposal }, { "job", &WaitFor::job } };

    auto lower = dsp::lowerCase (text);
    std::replace (lower.begin(), lower.end(), ',', ' ');

    for (std::string_view rest = lower; ! (rest = dsp::trimmed (rest)).empty();)
    {
        const auto end = std::min (rest.find_first_of (" \n\t"), rest.size());
        const auto word = rest.substr (0, end);
        rest.remove_prefix (end);

        const auto known = std::find_if (words.begin(), words.end(), [&] (auto& k) { return k.first == word || k.first + "s" == word; });
        if (known != words.end()) { w.*(known->second) = true; continue; }

        if (word.starts_with ("runway<"))
        {
            const auto seconds = dsp::readNumber (word.substr (7));
            if (! seconds || *seconds < 1) return Error { "until: runway< needs seconds, as in runway<300" };
            w.runway = *seconds;
            continue;
        }

        if (const auto id = (int) refNumber (word, 'x'); id != 0)
        {
            const auto* mix = state.plan != nullptr ? state.plan->mix (id) : nullptr;
            if (mix == nullptr) return Error { "until: there is no mix " + foreign (word, 20) + " in the plan" };
            w.places.push_back ({ mix->from, mix->atBar });
            continue;
        }

        if (const auto colon = word.find (':'); colon != std::string_view::npos)
        {
            const auto id = (int) refNumber (word.substr (0, colon), 'i');
            const auto* found = state.plan != nullptr ? state.plan->item (id) : nullptr;
            if (found == nullptr) return Error { "until: there is no item " + foreign (word.substr (0, colon), 20) + " in the plan" };
            const auto track = tracks.find (found->track);
            const auto bar = readBar (word.substr (colon + 1), track != nullptr ? barsOf (*track) : 0);
            if (! bar) return Error { "until: " + bar.error().message };
            w.places.push_back ({ id, *bar });
            continue;
        }

        return Error { "until: " + foreign (word, 30) + " isn't something to wait for. There are mix, item, runway<300, human, request, problem, proposal, job, a mix such as x7 and a place such as i8:65" };
    }

    return w;
}

bool WaitFor::wakes (const LogEntry& e) const
{
    using Kind = LogEntry::Kind;
    switch (e.kind)
    {
        case Kind::mixBegan:                            return mix;
        case Kind::itemBegan:                           return item;
        case Kind::taken: case Kind::givenBack:         return human;
        case Kind::said:                                return human && e.who == "you";
        case Kind::edited:                              return human && e.who == "you";
        case Kind::request:                             return request;
        case Kind::problem:                             return problem;
        case Kind::proposal:                            return proposal;
        case Kind::job:                                 return job;
        case Kind::setBegan: case Kind::setEnded:       return true;            // everything is different now
        case Kind::runwayShort: case Kind::autopilot:   return runway.has_value();
        case Kind::agentJoined: case Kind::agentLeft:   return false;
    }
    return false;
}

std::string WaitFor::holds (const Host& host, const session::State& state) const
{
    if (! isRunning (state)) return {};
    if (runway && host.runwaySeconds() < *runway) return "runway is under " + durationText (*runway);

    for (auto& p : places)
    {
        const auto name = refOf ('i', p.item) + ":" + plan::printBar (p.bar);
        const auto beat = state.timeline != nullptr ? beatOf (*state.timeline, p.item, p.bar) : std::nullopt;
        if (! beat) return name + " won't be heard any more, since the plan has changed";
        if (host.snapshot().beat >= *beat) return name + " is reached";
    }
    return {};
}

std::optional<int> longestWait (std::string_view client)
{
    const auto lower = dsp::lowerCase (client);
    if (lower.starts_with ("claude-ai") || lower.starts_with ("claude-desktop"))    return 230;
    if (lower.starts_with ("codex"))                                                return 280;
    if (lower.starts_with ("gemini"))                                               return 550;
    return {};
}
}
