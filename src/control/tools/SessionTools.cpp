#include "control/script/MixPlaces.h"
#include "control/script/PlanText.h"
#include "control/script/Statements.h"
#include "control/script/Values.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>

/** session, jobs and requests: short calls, carried out one after the other. */
namespace spritz::control
{
using namespace session;
namespace fs = std::filesystem;

namespace
{
using Commands = std::vector<std::pair<std::string_view, std::function<Result<std::string> (Arguments&)>>>;

/** Runs the lines in order. The first that fails ends it, and the reply says what was done before. */
ToolReply runLines (const Call& c, const Commands& commands, const char* tool)
{
    const auto script = c.text ("script");
    if (script.size() > 16 * 1024) return Error { "the script is longer than 16 KB" };
    const auto statements = parseStatements (script);
    if (! statements) return statements.error();
    if (statements->empty()) return Error { "the script is empty" };

    const auto nameOfCommand = [] (auto& known) { return std::string (known.first); };
    std::vector<std::string> names, done;
    std::transform (commands.begin(), commands.end(), std::back_inserter (names), nameOfCommand);

    const auto find = [&] (const std::string& name) { return std::find_if (commands.begin(), commands.end(), [&] (auto& known) { return known.first == name; }); };

    for (auto& s : *statements)
        if (s.kind != Statement::Kind::call || ! s.object.empty() || find (s.name) == commands.end())
        {
            const auto nearest = s.kind == Statement::Kind::call ? nearestWord (s.name, names) : "";
            return Error { "nothing done\nline " + std::to_string (s.line) + ": " + tool + " has " + joined (names, " ") + (nearest.empty() ? "" : "; did you mean " + nearest + "?") };
        }

    for (auto& s : *statements)
    {
        Arguments arguments (s);
        auto reply = find (s.name)->second (arguments);
        if (reply)
            if (const auto status = arguments.finish (s.name, ""); ! status) reply = status.error();
        if (! reply)
            return Error { "line " + std::to_string (s.line) + ": " + oneLine (reply.error().message, 800) + (done.empty() ? "" : "\nbefore that: " + joined (done, "; ")) };
        done.push_back (*reply);
    }

    return Answer { joined (done, "\n") };
}

Result<std::string> needed (Arguments& a, const char* name, const char* example)
{
    const auto* found = a.next (name);
    if (found == nullptr || dsp::trimmed (*found).empty()) return Error { "write it as " + std::string (example) };
    return *found;
}

/** Turns "ok" into words, and passes an error on. */
Result<std::string> said (const Status& status, std::string text)
{
    if (! status) return status.error();
    return text;
}

std::string lastRevision (const Call& c)
{
    const auto state = c.host.state();
    return "r" + std::to_string (state->revision) + (state->history.empty() ? "" : " " + foreign (state->history.back().label));
}
}

ToolReply sessionTool (const Call& c)
{
    const auto allowed = [&] (Permission p, const char* what) { return mustBeAllowed (c.by, p, what); };

    const auto proposal = [&] (Arguments& a) -> Result<int>
    {
        const auto ref = needed (a, "proposal", "accept(p3)");
        if (! ref) return ref.error();
        const auto id = (int) refNumber (*ref, 'p');
        const auto& all = c.state->proposals;
        if (std::none_of (all.begin(), all.end(), [id] (auto& p) { return p.id == id; })) return Error { "there is no open proposal " + foreign (*ref, 20) };
        return id;
    };

    const Commands commands {
        { "control", [&] (Arguments& a) -> Result<std::string>
          {
              const auto what = needed (a, "what", "control('take') or control('release')");
              if (! what) return what.error();
              if (*what == "release") return said (c.host.leaveBooth (c.by.connection), "the booth is free");
              if (*what != "take") return Error { "write control('take') or control('release')" };
              if (const auto ok = allowed (Permission::perform, "the booth"); ! ok) return ok.error();
              return said (c.host.takeBooth (c.by.connection), "you have the booth, so live works. Leave it with control('release')");
          } },
        { "undo", [&] (Arguments&) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::perform, "undo"); ! ok) return ok.error();
              const auto status = c.host.undo (c.by);
              return said (status, "undone. Now " + lastRevision (c));
          } },
        { "redo", [&] (Arguments&) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::perform, "redo"); ! ok) return ok.error();
              const auto status = c.host.redo (c.by);
              return said (status, "done again. Now " + lastRevision (c));
          } },
        { "accept", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::perform, "accept"); ! ok) return ok.error();
              const auto id = proposal (a);
              if (! id) return id.error();
              const auto status = c.host.accept (*id, c.by);
              return said (status, refOf ('p', *id) + " accepted. Now " + lastRevision (c));
          } },
        { "reject", [&] (Arguments& a) -> Result<std::string>
          {
              const auto id = proposal (a);
              if (! id) return id.error();
              const auto& all = c.state->proposals;
              const bool isOwn = std::find_if (all.begin(), all.end(), [&] (auto& p) { return p.id == *id; })->author == c.by.name;
              if (const auto ok = allowed (isOwn ? Permission::suggest : Permission::perform, "reject"); ! ok) return ok.error();
              return said (c.host.reject (*id, c.by), refOf ('p', *id) + " is withdrawn");
          } },
        { "goal", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::perform, "goal"); ! ok) return ok.error();
              const auto text = needed (a, "text", "goal('build to 01:00, then melodic')");
              if (! text) return text.error();
              c.host.setGoal (oneLine (*text, 300));
              return std::string ("the goal is " + foreign (*text, 300));
          } },
        { "note", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::suggest, "note"); ! ok) return ok.error();
              const auto text = needed (a, "text", "note('the crowd likes piano house')");
              if (! text) return text.error();

              // The oldest notes make way. They are one text, so that a person can edit it.
              auto notes = c.host.state()->notes;
              notes += (notes.empty() ? "" : "\n") + c.by.name + ": " + oneLine (*text, 300);
              while (notes.size() > 1500 && notes.find ('\n') != std::string::npos) notes.erase (0, notes.find ('\n') + 1);
              c.host.setNotes (notes);
              return std::string ("noted; status(show='agents') prints the notes");
          } },
        { "say", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::suggest, "say"); ! ok) return ok.error();
              const auto text = needed (a, "text", "say('I kept the energy down until midnight')");
              if (! text) return text.error();
              c.host.say (c.by, oneLine (*text, 500));
              return std::string ("the human sees it");
          } },
        { "start", [&] (Arguments& a) -> Result<std::string>
          {
              a.next ("what");      // start(plan) means the same
              if (const auto ok = allowed (Permission::perform, "start"); ! ok) return ok.error();
              return said (c.host.start (c.by), "the set has started");
          } },
        { "stop", [&] (Arguments&) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::full, "stop"); ! ok) return ok.error();
              return said (c.host.stop (c.by), "the set has ended");
          } },
        { "pause", [&] (Arguments&) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::perform, "pause"); ! ok) return ok.error();
              return said (c.host.pause (true, c.by), "paused; resume() goes on from the same place");
          } },
        { "resume", [&] (Arguments&) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::perform, "resume"); ! ok) return ok.error();
              return said (c.host.pause (false, c.by), "the set goes on");
          } },
        { "record", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = allowed (Permission::full, "record"); ! ok) return ok.error();
              const auto* text = a.next ("on");
              const auto on = readSwitch (text != nullptr ? *text : "on");
              if (! on) return on.error();
              return said (c.host.record (*on, c.by), *on ? "recording" : "the recording has ended");
          } } };

    return runLines (c, commands, "session");
}

//==============================================================================
namespace
{
/** The folder that somebody opened for agents and that a path is in, after following every link. */
Result<fs::path> insideOpenFolder (const Call& c, const std::string& given, bool mustExist)
{
    // Windows would already ask the server of such a path for permission while its links are being followed.
    if (given.find ("://") != std::string::npos || given.starts_with ("\\\\") || given.starts_with ("//"))
        return Error { "only folders on this computer, not addresses on the net" };
    if (c.state->openFolders.empty()) return Error { "the human has opened no folder for agents. Ask them to, in Spritz DJ's settings" };

    std::error_code error;
    fs::path path = fs::path (std::u8string (given.begin(), given.end()));
    const auto first = fs::path (std::u8string (c.state->openFolders.front().begin(), c.state->openFolders.front().end()));
    if (path.is_relative()) path = first / path;

    const auto real = mustExist ? fs::canonical (path, error) : fs::weakly_canonical (path, error);
    std::vector<std::string> open;

    if (! error)
        for (auto& folder : c.state->openFolders)
        {
            open.push_back (foreign (folder, 200));
            std::error_code problem;
            const auto root = fs::canonical (fs::path (std::u8string (folder.begin(), folder.end())), problem);
            if (problem) continue;
            const auto [end, unused] = std::mismatch (root.begin(), root.end(), real.begin(), real.end());
            if (end == root.end()) return real;
        }

    // Whether something exists outside is not for an agent to find out.
    if (open.empty()) for (auto& folder : c.state->openFolders) open.push_back (foreign (folder, 200));
    return Error { foreign (given, 120) + " isn't there, or isn't in a folder that is open to agents: " + joined (open) };
}

std::string utf8 (const fs::path& path)
{
    const auto text = path.u8string();
    return { text.begin(), text.end() };
}

Result<std::vector<TrackId>> tracksIn (const Call& c, Arguments& a, const char* example)
{
    std::vector<TrackId> ids;
    while (const auto* ref = a.next ("tracks"))
    {
        const auto track = trackFor (c, *ref);
        if (! track) return track.error();
        ids.push_back ((*track)->id);
        if (ids.size() > 200) return Error { "at most 200 tracks at a time" };
    }

    if (ids.empty()) return Error { "write it as " + std::string (example) };
    return ids;
}
}

ToolReply jobsTool (const Call& c)
{
    const auto started = [] (int id, const std::string& what) { return refOf ('j', id) + " " + what + ". wait(until='job') tells when it is done"; };

    const Commands commands {
        { "analyze", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = mustBeAllowed (c.by, Permission::perform, "analyze"); ! ok) return ok.error();
              const auto ids = tracksIn (c, a, "analyze(t812, t90)");
              if (! ids) return ids.error();
              return started (c.host.analyze (*ids, c.by), "analyzes " + std::to_string (ids->size()) + (ids->size() == 1 ? " track" : " tracks"));
          } },
        { "stems", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = mustBeAllowed (c.by, Permission::perform, "stems"); ! ok) return ok.error();
              const auto ids = tracksIn (c, a, "stems(t812, t90)");
              if (! ids) return ids.error();
              return started (c.host.separate (*ids, c.by), "separates " + std::to_string (ids->size()) + (ids->size() == 1 ? " track" : " tracks") + " into stems");
          } },
        { "import", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = mustBeAllowed (c.by, Permission::full, "import"); ! ok) return ok.error();
              const auto given = needed (a, "folder", "import('/music/new')");
              if (! given) return given.error();
              const auto path = insideOpenFolder (c, *given, true);
              if (! path) return path.error();
              return started (c.host.import (utf8 (*path), c.by), "reads " + foreign (utf8 (*path), 200));
          } },
        { "export", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = mustBeAllowed (c.by, Permission::full, "export"); ! ok) return ok.error();
              const auto given = needed (a, "file", "export('set.wav')");
              if (! given) return given.error();
              const auto path = insideOpenFolder (c, *given, false);
              if (! path) return path.error();
              if (dsp::lowerCase (utf8 (path->extension())) != ".wav") return Error { "the name has to end in .wav" };
              if (utf8 (path->filename()).find (':') != std::string::npos) return Error { "the name can't have a colon" };      // on Windows, a part of another file
              std::error_code error;
              if (fs::exists (fs::symlink_status (*path, error))) return Error { foreign (utf8 (path->filename())) + " exists, and agents can't replace files; choose another name" };
              if (! fs::is_directory (path->parent_path(), error)) return Error { "there is no folder " + foreign (utf8 (path->parent_path()), 200) };
              return started (c.host.exportSet (utf8 (*path), c.by), "writes " + foreign (utf8 (*path), 200));
          } },
        { "list", [&] (Arguments&) -> Result<std::string>
          {
              std::vector<std::string> list;
              for (auto& j : c.host.state()->jobs)
                  list.push_back (refOf ('j', j.id) + " " + foreign (oneLine (j.what), 160) + (! j.problem.empty() ? " failed, " + foreign (oneLine (j.problem), 160) : j.isDone ? " done"
                                                                                          : " " + std::to_string ((int) (j.progress * 100)) + " %"));
              return list.empty() ? std::string ("no jobs") : joined (list, "\n");
          } },
        { "cancel", [&] (Arguments& a) -> Result<std::string>
          {
              if (const auto ok = mustBeAllowed (c.by, Permission::perform, "cancel"); ! ok) return ok.error();
              const auto ref = needed (a, "job", "cancel(j3)");
              if (! ref) return ref.error();
              const auto id = (int) refNumber (*ref, 'j');
              const auto jobs = c.host.state()->jobs;
              if (std::none_of (jobs.begin(), jobs.end(), [id] (auto& j) { return j.id == id && ! j.isDone; })) return Error { foreign (*ref, 20) + " isn't a job that is running" };
              c.host.cancelJob (id);
              return refOf ('j', id) + " is canceled";
          } } };

    return runLines (c, commands, "jobs");
}

//==============================================================================
namespace
{
Result<std::string> answerOne (const Call& c, std::string_view line)
{
    const auto word = [&line]
    {
        line = dsp::trimmed (line);
        const auto end = std::min (line.find (' '), line.size());
        const auto result = std::string (line.substr (0, end));
        line.remove_prefix (end);
        return result;
    };

    const auto ref = word(), what = dsp::lowerCase (word()), item = word();
    const auto id = (int) refNumber (ref, 'q');
    const auto& all = c.state->requests;
    if (std::none_of (all.begin(), all.end(), [id] (auto& r) { return r.id == id; })) return Error { "there is no request " + foreign (ref, 20) };

    if (what == "no" || what == "later")
    {
        if (const auto status = c.host.answerRequest (id, what); ! status) return status.error();
        return ref + (what == "no" ? " is closed" : " stays for later");
    }

    if (what != "plan") return Error { "answer with 'q4 plan i12', 'q5 later' or 'q6 no'" };
    const auto* planned = c.state->plan != nullptr ? c.state->plan->item ((int) refNumber (item, 'i')) : nullptr;
    if (planned == nullptr) return Error { ref + ": there is no item " + foreign (item, 20) + " in the plan; add the track with edit first" };
    if (const auto status = c.host.answerRequest (id, "plan " + item); ! status) return status.error();

    const auto* place = c.state->timeline != nullptr ? c.state->timeline->find (planned->id) : nullptr;
    return ref + " is in the plan as " + item + " " + titleOf (c.host.tracks().find (planned->track).get())
             + (place != nullptr && isRunning (*c.state) ? " at about " + clockText (c.host.now() + (std::int64_t) (1000 * secondsUntil (c.host, *c.state->timeline, place->startBeat))) : "");
}

/** Tracks for what a guest wrote. "Anything by Lune, please?" is no title, so if nothing has all of the words, the
    one that the fewest tracks have tells most. */
library::Matches matchesFor (const Host& host, library::Query query)
{
    auto all = host.search (query);
    if (! all.items.empty()) return all;

    constexpr std::array<std::string_view, 24> common { "play", "please", "anything", "something", "some", "song", "songs", "track", "tracks", "music", "more", "next", "after",
                                                        "before", "sooner", "later", "with", "from", "like", "that", "this", "then", "good", "really" };
    constexpr int tooMany = 12;
    auto text = dsp::lowerCase (query.text);
    for (auto& ch : text) if ((unsigned char) ch < 128 && ! std::isalnum ((unsigned char) ch)) ch = ' ';

    library::Matches best;
    for (std::string_view rest = text; ! (rest = dsp::trimmed (rest)).empty();)
    {
        const auto word = rest.substr (0, rest.find (' '));
        rest.remove_prefix (word.size());
        if (word.size() < 4 || std::find (common.begin(), common.end(), word) != common.end()) continue;
        query.text = std::string (word);
        if (auto found = host.search (query); found.total > 0 && found.total <= (best.items.empty() ? tooMany : best.total - 1)) best = std::move (found);
    }
    return best;
}
}

ToolReply requestsTool (const Call& c)
{
    std::string text;

    if (const auto answers = c.text ("answer"); ! answers.empty())
    {
        if (const auto ok = mustBeAllowed (c.by, Permission::perform, "answering requests"); ! ok) return ok.error();

        for (std::string_view rest = answers; ! rest.empty();)
        {
            const auto end = std::min (rest.find_first_of ("\n;"), rest.size());
            const auto line = dsp::trimmed (rest.substr (0, end));
            rest.remove_prefix (std::min (end + 1, rest.size()));
            if (line.empty()) continue;
            const auto reply = answerOne (c, line);
            if (! reply) return Error { reply.error().message + (text.empty() ? "" : "\nbefore that: " + text) };
            text += *reply + "\n";
        }
    }

    const auto state = c.host.state();
    const bool showAll = c.text ("show") == "all";
    const auto* last = state->plan != nullptr && ! state->plan->items.empty() ? &state->plan->items.back() : nullptr;
    std::string list;

    for (auto& r : state->requests)
    {
        const bool isOpen = r.answer.empty() || r.answer == "later";
        if (! isOpen && ! showAll) continue;
        list += "\nq" + std::to_string (r.id) + " " + foreign (r.text) + " (" + std::to_string (r.people) + (r.people == 1 ? " person" : " people") + ")"
                  + (r.answer.empty() ? "" : " answered: " + oneLine (r.answer, 40));
        if (! isOpen) continue;

        library::Query query;
        query.text = oneLine (r.text, 80);
        // A minus or a filter in a guest's text would be taken as one.
        for (auto& ch : query.text) if (std::string_view ("=~<>-'\"").find (ch) != std::string_view::npos) ch = ' ';
        query.limit = 3;
        if (last != nullptr) { query.after = last->track; query.sort = library::SortBy::fit; }

        const auto matches = matchesFor (c.host, query);
        for (auto& m : matches.items)
            list += "\n  " + trackLine (m.track->id, m.track) + (last != nullptr ? " | fits after " + refOf ('i', last->id) + ": " + std::to_string ((int) std::lround (m.fit)) : "");
        if (matches.items.empty()) list += "\n  nothing like it in the library";
    }

    return Answer { text + (list.empty() ? "no open requests" : (showAll ? "requests:" : "open:") + list) };
}
}
