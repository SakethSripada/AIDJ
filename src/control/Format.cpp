#include "Format.h"
#include "base/Text.h"
#include "control/script/PlanText.h"
#include "control/script/Values.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <cmath>
#include <ctime>

namespace spritz::control
{
using session::LogEntry;
using session::Mode;

std::string clockText (std::int64_t milliseconds)
{
    const auto seconds = (std::time_t) (milliseconds / 1000);
    std::tm local {};
#ifdef _WIN32
    localtime_s (&local, &seconds);
#else
    localtime_r (&seconds, &local);
#endif
    char text[16] {};
    std::strftime (text, sizeof (text), "%H:%M:%S", &local);
    return text;
}

std::string durationText (double given)
{
    const auto seconds = (long long) std::llround (std::max (0.0, std::isfinite (given) ? given : 0.0));
    const auto two = [] (long long n) { return (n < 10 ? "0" : "") + std::to_string (n); };
    const auto hours = seconds / 3600, minutes = seconds / 60 % 60;
    return (hours > 0 ? std::to_string (hours) + ":" + two (minutes) : std::to_string (minutes)) + ":" + two (seconds % 60);
}

SetPlace placeAt (const plan::Timeline& timeline, double beat)
{
    SetPlace result;

    for (auto& p : timeline.places)
    {
        if (p.isLayer || beat < p.startBeat || beat >= p.endBeat) continue;

        // While two are heard, the new one counts from where it takes over.
        const auto mix = std::find_if (timeline.mixes.begin(), timeline.mixes.end(), [&] (auto& m) { return std::abs (m.startBeat - p.startBeat) < 1.0e-6; });
        if (result.item != nullptr && mix != timeline.mixes.end() && beat < mix->switchBeat) continue;
        result = { &p, p.trackBeatAt (beat) / 4 };
    }

    return result;
}

double secondsUntil (const Host& host, const plan::Timeline& timeline, double beat)
{
    return (timeline.tempo.frameAt (beat) - (double) host.snapshot().frame) / host.sampleRate();
}

bool isRunning (const session::State& s)        { return s.mode != Mode::idle; }

std::string header (const Host& host, const session::State& state)
{
    auto text = "r" + std::to_string (state.revision) + " | " + clockText (host.now()) + " | ";
    if (state.timeline == nullptr || state.plan == nullptr || state.timeline->places.empty())
        return text + (isRunning (state) ? "playing, but nothing is planned" : "no set is running and nothing is planned");

    const auto& timeline = *state.timeline;
    if (! isRunning (state)) return text + "not started | " + durationText ((double) (timeline.end - timeline.places.front().start) / host.sampleRate()) + " planned";

    const auto snapshot = host.snapshot();
    const auto fence = host.fence();
    const auto now = placeAt (timeline, snapshot.beat), then = placeAt (timeline, fence.beat);

    if (now.item == nullptr)    text += "past the end of the plan";
    else                        text += refOf ('i', now.item->id) + " bar " + std::to_string ((int) std::floor (now.bar) + 1);
    if (state.mode == Mode::paused)     text += ", paused";
    if (state.mode == Mode::handsOn)    text += ", a person has taken over";

    text += " | runway " + durationText (host.runwaySeconds());
    if (! state.plan->items.empty()) text += " to " + refOf ('i', state.plan->items.back().id);

    if (then.item != nullptr)
        text += std::string (" | fence ") + (now.item != nullptr && then.item->id == now.item->id ? "" : refOf ('i', then.item->id) + " ") + "bar "
                  + std::to_string ((int) std::ceil (then.bar - 1.0e-6) + 1);
    return text;
}

std::string eventText (const LogEntry& e)
{
    using Kind = LogEntry::Kind;
    const auto kind = [&]() -> std::string
    {
        switch (e.kind)
        {
            case Kind::mixBegan:        return "mix began";
            case Kind::itemBegan:       return "item began";
            case Kind::edited:          return "edited";
            case Kind::taken:           return "taken";
            case Kind::givenBack:       return "given back";
            case Kind::request:         return "request";
            case Kind::problem:         return "problem";
            case Kind::proposal:        return "proposal";
            case Kind::job:             return "job";
            case Kind::said:            return "said";
            case Kind::setBegan:        return "set began";
            case Kind::setEnded:        return "set ended";
            case Kind::agentJoined:     return "agent joined";
            case Kind::agentLeft:       return "agent left";
            case Kind::autopilot:       return "autopilot";
            case Kind::runwayShort:     return "runway is short";
        }
        return "event";
    }();

    // Requests come from guests, and what is said from anyone. The rest is by this program, but may name a track.
    const bool isForeign = e.kind == Kind::request || e.kind == Kind::said;
    auto text = "e" + std::to_string (e.number) + " " + clockText (e.at) + " " + kind;
    if (! e.who.empty()) text += " by " + oneLine (e.who, 40);
    if (! e.text.empty()) text += ": " + (isForeign ? foreign (e.text, 160) : quoteUnlessWord (oneLine (e.text)));
    return text;
}

std::string printBpm (double bpm)       { return dsp::printNumber (bpm, 1); }

std::string soundOf (const Track& t, int semitones)
{
    const auto* a = t.analysis.get();
    if (a == nullptr) return (t.fileBpm > 0 ? printBpm (t.fileBpm) + " by its tag, " : "") + "not analyzed";
    auto text = printBpm (a->grid.bpm());
    if (a->key) text += " " + a->key->transposed (semitones).camelot();
    return text + " e" + std::to_string ((int) std::lround (a->energy));
}

std::string trackLine (TrackId id, const TrackRef& track)
{
    return refOf ('t', id) + " " + titleOf (track.get()) + (track != nullptr ? " " + soundOf (*track) : "");
}

std::string joined (const std::vector<std::string>& parts, std::string_view separator)
{
    std::string text;
    for (auto& p : parts) text += (text.empty() ? "" : std::string (separator)) + p;
    return text.empty() ? "nothing" : text;
}
}
