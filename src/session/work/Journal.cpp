#include "Journal.h"
#include "session/plan/PlanJson.h"
#include <filesystem>
#include <nlohmann/json.hpp>

namespace spritz::session
{
using nlohmann::json;

namespace
{
constexpr std::int64_t longest = 8 << 20;       // bytes, then it begins again with only the latest

std::filesystem::path pathOf (const std::string& utf8)      { return std::u8string (utf8.begin(), utf8.end()); }

// Titles come from files and may hold anything, also what isn't UTF-8.
std::string lineOf (const json& j)              { return j.dump (-1, ' ', false, json::error_handler_t::replace) + "\n"; }

json toJson (const Revision& r)
{
    return { { "number", r.number }, { "author", r.author }, { "label", r.label }, { "why", r.why }, { "script", r.script }, { "at", r.at }, { "undoes", r.undoes } };
}

Revision revisionFrom (const json& j)
{
    return { j.at ("number").get<int>(), j.value ("author", ""), j.value ("label", ""), j.value ("why", ""), j.value ("script", ""), j.value ("at", std::int64_t (0)), j.value ("undoes", 0) };
}
}

Journal::Journal (std::string f, bool hasThread) : file (std::move (f)), writer (hasThread ? 1 : 0, Workers::Urgency::normal)
{
    if (file.empty()) return;
    read();
    startAfresh();
}

Journal::~Journal()
{
    // What waits is written first.
    while (writer.runOne()) {}
    std::mutex m;
    std::condition_variable isDone;
    bool done = false;
    if (! file.empty() && writer.hasThreads())
    {
        writer.post ([&] { const std::lock_guard lock (m); done = true; isDone.notify_all(); });
        std::unique_lock lock (m);
        isDone.wait (lock, [&] { return done; });
    }
    writer.stop();
}

void Journal::read()
{
    std::ifstream in (pathOf (file), std::ios::binary);

    for (std::string line; std::getline (in, line);)
    {
        // The last line may be cut off in the middle, which costs no more than that line.
        const auto j = json::parse (line, nullptr, false);
        if (! j.is_object()) continue;

        try
        {
            const auto kind = j.value ("kind", "");
            if (kind == "plan")
            {
                auto plan = planFromJson (j.at ("plan"));
                if (! plan) continue;
                memory.plan = std::make_shared<const plan::SetPlan> (std::move (*plan));
                memory.history.push_back (revisionFrom (j.at ("revision")));
                lastPlan = line + "\n";
            }
            else if (kind == "at")      memory.position = Position { j.at ("item").get<int>(), j.at ("bar").get<double>(), j.value ("playing", false) };
            else if (kind == "closed")  memory.position.reset();
            else if (kind == "state")
            {
                memory.goal = j.value ("goal", "");
                memory.notes = j.value ("notes", "");
                memory.houseRules = j.value ("houseRules", "");
                memory.set = j.value ("set", "");
                memory.autopilotIsOn = j.value ("autopilot", true);
                memory.openFolders = j.value ("openFolders", std::vector<std::string>());
                memory.lastEvent = j.value ("lastEvent", std::uint64_t (0));
                memory.lastProposal = j.value ("lastProposal", 0);
                memory.lastJob = j.value ("lastJob", 0);
                memory.requests.clear();
                for (auto& r : j.value ("requests", json::array()))
                    memory.requests.push_back ({ r.value ("id", 0), r.value ("text", ""), r.value ("people", 1), r.value ("at", std::int64_t (0)), r.value ("answer", "") });
                lastState = line + "\n";
            }
        }
        catch (const json::exception&) {}
    }
}

/** The file becomes short again. It is replaced only once the new one is complete. */
void Journal::startAfresh()
{
    out.close();
    const auto path = pathOf (file);
    auto next = path;
    next += ".new";

    {
        std::ofstream fresh (next, std::ios::binary | std::ios::trunc);
        fresh << lastPlan << lastState;
        if (memory.position) fresh << lineOf ({ { "kind", "at" }, { "item", memory.position->item }, { "bar", memory.position->bar }, { "playing", memory.position->isPlaying } });
        fresh.flush();
        written = (std::int64_t) (lastPlan.size() + lastState.size());
        if (! fresh) { out.open (path, std::ios::binary | std::ios::app); written = 0; return; }
    }

    std::error_code problem;
    std::filesystem::rename (next, path, problem);
    out.clear();
    out.open (path, std::ios::binary | std::ios::app);
}

void Journal::append (std::string line, std::string* keep)
{
    if (file.empty()) return;

    writer.post ([this, text = std::move (line), keep]
    {
        out << text << std::flush;
        out.clear();                            // a full disk may have room again later
        written += (std::int64_t) text.size();
        if (keep != nullptr) *keep = text;
        if (written > longest + (std::int64_t) (lastPlan.size() + lastState.size())) startAfresh();
    });
    if (! writer.hasThreads()) while (writer.runOne()) {}
}

void Journal::note (const Revision& r, const plan::SetPlan& plan)
{
    if (! file.empty()) append (lineOf ({ { "kind", "plan" }, { "revision", toJson (r) }, { "plan", session::toJson (plan) } }), &lastPlan);
}

void Journal::note (const Position& p)
{
    if (file.empty()) return;
    writer.post ([this, p] { memory.position = p; });
    append (lineOf ({ { "kind", "at" }, { "item", p.item }, { "bar", p.bar }, { "playing", p.isPlaying } }));
}

void Journal::note (const State& s, const std::string& set)
{
    if (file.empty()) return;
    auto requests = json::array();
    for (auto& r : s.requests) requests.push_back ({ { "id", r.id }, { "text", r.text }, { "people", r.people }, { "at", r.at }, { "answer", r.answer } });

    append (lineOf ({ { "kind", "state" }, { "goal", s.goal }, { "notes", s.notes }, { "houseRules", s.houseRules }, { "set", set },
                      { "autopilot", s.autopilotIsOn }, { "openFolders", s.openFolders }, { "requests", std::move (requests) }, { "lastEvent", s.lastEvent },
                      { "lastProposal", s.proposals.empty() ? 0 : s.proposals.back().id }, { "lastJob", s.jobs.empty() ? 0 : s.jobs.back().id } }), &lastState);
}

void Journal::close()
{
    if (file.empty()) return;
    writer.post ([this] { memory.position.reset(); });
    append (lineOf ({ { "kind", "closed" } }));
}
}
