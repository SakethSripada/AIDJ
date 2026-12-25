#include "FakeHost.h"
#include "control/script/Values.h"
#include "dsp/core/Numbers.h"
#include "plan/Styles.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <thread>

namespace spritz::control::test
{
using namespace session;
using Kind = LogEntry::Kind;

TrackRef invent (const Sketch& s)
{
    Track track;
    track.id = s.id;
    track.path = "/secret/music/" + std::to_string (s.id) + ".flac";
    track.title = s.title;
    track.artist = s.artist;
    track.genre = "House";
    track.hasStems = s.hasStems;
    track.seconds = s.bars * 240 / s.bpm;
    track.fileBpm = s.bpm;
    track.cues = { { 0, 0.25, 0, "in" }, { 2, 0.25 + 64 * 240 / s.bpm, 0, "drop" } };
    if (! s.isAnalyzed) return std::make_shared<const Track> (std::move (track));

    auto analysis = std::make_shared<TrackAnalysis>();
    auto& a = *analysis;
    a.grid = BeatGrid::steady (0.25, s.bpm);
    a.gridConfidence = 0.95f;
    a.key = Key::parse (s.key);
    a.keyConfidence = 0.9f;
    a.energy = s.energy;
    a.loudness = -9;
    a.bars = s.bars;
    a.seconds = a.audibleEnd = track.seconds;
    for (auto& v : s.vocals) a.vocals.push_back ({ v.start * 4, v.end * 4 });
    for (int bar = 0; bar < s.bars; bar += 8) a.phrases.push_back (bar);

    using Part = Section::Kind;
    const auto section = [&] (Part kind, int from, int to, float less, bool drums, bool bass)
    {
        const bool sings = std::any_of (s.vocals.begin(), s.vocals.end(), [&] (auto& v) { return v.start < to && v.end > from; });
        a.sections.push_back ({ kind, from, to - from, std::max (1.0f, s.energy - less), drums, bass, sings, 0.9f });
    };
    const int half = s.bars / 16 * 8, outro = (s.bars - 16) / 8 * 8;
    section (Part::intro, 0, 16, 3, true, false);
    section (Part::verse, 16, half - 16, 1, true, true);
    section (Part::breakdown, half - 16, half, 4, false, false);
    section (Part::drop, half, outro, 0, true, true);
    section (Part::outro, outro, s.bars, 3, true, false);

    for (auto& part : a.sections)
        for (int bar = part.bar; bar < part.end(); ++bar)
        {
            const bool sings = std::any_of (s.vocals.begin(), s.vocals.end(), [&] (auto& v) { return bar + 1 > v.start && bar < v.end; });
            a.barEnergy.push_back (part.energy);
            a.stemActivity.push_back ({ part.hasDrums ? 0.9f : 0.05f, part.hasBass ? 0.8f : 0.0f, 0.3f + part.energy / 20, sings ? 0.9f : 0.0f });
        }

    a.stemActivityIsEstimated = false;
    track.analysis = std::move (analysis);
    return std::make_shared<const Track> (std::move (track));
}

FakeHost::FakeHost (bool isPlaying)
{
    add ({ 7, "Glasshouse", "Mira Voss", 126, "8A", 129, 7, { { 40, 56 } } });
    add ({ 8, "Night Bus", "Oru", 126, "9A", 145, 7, { { 24, 40 }, { 88, 96 } } });
    add ({ 9, "Paper Tigers", "Sable", 127, "9A", 137, 8 });
    add ({ 5, "Say It Again", "Lune", 125, "8A", 97, 6, { { 0, 64 } } });
    add ({ 90, "Halcyon", "Oru", 126, "9A", 145, 7 });
    add ({ 344, "Undertow", "Sable", 125, "4A", 129, 8, { { 8, 100 } } });
    add ({ 812, "Rooms", "Mira Voss", 127, "8B", 161, 8 });
    add ({ 900, "Fresh", "Nobody", 128, "1A", 100, 5, {}, false, false });

    plan::SetPlan plan;
    for (int i : { 7, 8, 9 }) { plan::Item item; item.id = i; item.track = i; item.author = "you"; plan.items.push_back (item); }
    plan.items[2].isAutomatic = true;
    plan.items[0].loops = { { 80, 4, 2 } };
    plan.nextId = 10;

    for (int i : { 7, 8 })
    {
        plan::Mix m;
        m.id = i;
        m.from = i;
        m.to = i + 1;
        m.atBar = i == 7 ? 112 : 128;
        m.bars = 16;
        m.switchBar = 8;
        m.style = "bass swap";
        plan.mixes.push_back (m);
    }

    plan::Layer layer;
    layer.id = 3; layer.over = 8; layer.track = 5; layer.atBar = 48; layer.stems = maskOf (Stem::vocals);
    plan.layers = { layer };
    plan::Hit hit;
    hit.id = 2; hit.over = 8; hit.atBar = 64; hit.sample = "impact";
    plan.hits = { hit };

    for (auto& m : plan.mixes)
        if (const auto s = plan::applyStyle (m, plan, shelf); ! s) throw std::runtime_error (s.error().message);
    for (auto& p : shown.decks) p = {};

    change ([&] (State& s)
    {
        s.requests = { { 4, "Undertow", 1, 0, "" }, { 5, "anything by Lune?", 3, 0, "" }, { 6, "polka", 1, 0, "" } };
        s.goal = "build to 01:00, then melodic";
        if (isPlaying) s.mode = Mode::playing;
    });

    if (const auto s = publish (plan, { 0, "you", "The beginning", "", "" }); ! s) throw std::runtime_error (s.error().message);
    advance (8);

    EditRequest idea { "i9.gain = -1", "Quieter", "It is louder than the rest", { "gemini", Permission::suggest, false, 0 }, {} };
    idea.how = EditRequest::How::propose;
    if (const auto r = edit (idea); ! r) throw std::runtime_error (r.error().message);
}

void FakeHost::add (const Sketch& s)            { const std::lock_guard lock (mutex); shelf.all[s.id] = invent (s); }

//==============================================================================
void FakeHost::tell()
{
    std::vector<std::function<void()>> all;
    { const std::lock_guard lock (mutex); for (auto& [n, f] : listeners) all.push_back (f); }
    for (auto& f : all) f();
}

void FakeHost::change (const std::function<void (State&)>& f)
{
    {
        const std::lock_guard lock (mutex);
        auto next = std::make_shared<State> (*current);
        f (*next);
        next->lastEvent = events.empty() ? 0 : events.back().number;
        current = std::move (next);
    }
    tell();
}

void FakeHost::log (Kind kind, std::string who, std::string text)
{
    {
        const std::lock_guard lock (mutex);
        events.push_back ({ events.empty() ? 1 : events.back().number + 1, now(), kind, std::move (who), std::move (text) });
    }
    change ([] (State&) {});
}

void FakeHost::allow (Permission p)             { change ([p] (State& s) { for (auto& a : s.agents) a.permission = p; }); }

void FakeHost::advance (double seconds)
{
    std::vector<LogEntry> begun;
    {
        const std::lock_guard lock (mutex);
        const auto before = shown.beat;
        frame += seconds * sampleRate();
        const auto& t = *current->timeline;
        shown.frame = (Frame) frame;
        shown.beat = t.tempo.beatAt (frame);
        shown.bpm = t.tempo.bpmAt (frame);
        shown.shortTermLoudness = -8.9f;

        if (current->mode == Mode::playing)
            for (auto& m : t.mixes)
                if (m.startBeat > before && m.startBeat <= shown.beat) begun.push_back ({ 0, 0, Kind::mixBegan, "", refOf ('x', m.id) });

        for (auto& d : shown.decks) d.isLoaded = d.isPlaying = false;
        for (auto& p : t.places)
            if (shown.beat >= p.startBeat && shown.beat < p.endBeat)
            {
                auto& d = shown.decks[(std::size_t) p.deck];
                d.isLoaded = d.isPlaying = true;
                d.track = (std::uint64_t) p.track;
                d.beat = p.trackBeatAt (shown.beat);
            }
    }
    for (auto& e : begun) log (e.kind, e.who, e.text);

    std::vector<Job> finished;
    change ([&] (State& s) { for (auto& j : s.jobs) if (! j.isDone && seconds >= 1) { j.isDone = true; j.progress = 1; finished.push_back (j); } });
    for (auto& j : finished) log (Kind::job, "", refOf ('j', j.id) + " " + j.what + " is done");
}

void FakeHost::hold (int deck, engine::ParamId id, bool isHeld)
{
    const std::lock_guard lock (mutex);
    auto& bits = shown.deckHeld[(std::size_t) deck][id.index / 64];
    const auto bit = std::uint64_t (1) << (id.index % 64);
    bits = isHeld ? bits | bit : bits & ~bit;
}

void FakeHost::takeDeck (int deck, bool isTaken)    { const std::lock_guard lock (mutex); shown.decks[(std::size_t) deck].isTaken = isTaken; }

//==============================================================================
std::shared_ptr<const State> FakeHost::state() const    { const std::lock_guard lock (mutex); return current; }
engine::Snapshot FakeHost::snapshot() const             { const std::lock_guard lock (mutex); return shown; }
std::int64_t FakeHost::now() const                      { const std::lock_guard lock (mutex); return 1800000000000 + (std::int64_t) (frame / 44.1); }

Host::Fence FakeHost::fence() const
{
    const std::lock_guard lock (mutex);
    const auto at = (Frame) (frame + 3.8 * 44100);      // two bars
    return { at, current->timeline->tempo.beatAt ((double) at) };
}

double FakeHost::runwaySeconds() const
{
    const std::lock_guard lock (mutex);
    return std::max (0.0, ((double) current->timeline->end - frame) / 44100);
}

library::Matches FakeHost::search (const library::Query& q) const
{
    const std::lock_guard lock (mutex);
    std::vector<std::string> words;
    for (std::string_view rest = q.text; ! (rest = dsp::trimmed (rest)).empty();)
    {
        const auto end = std::min (rest.find (' '), rest.size());
        const auto word = dsp::lowerCase (rest.substr (0, end));
        if (word.find_first_of ("=~<>") == std::string::npos) words.push_back (word);
        rest.remove_prefix (end);
    }

    library::Matches found;
    const auto from = q.after ? shelf.find (*q.after) : nullptr;
    for (auto& [id, t] : shelf.all)
    {
        const auto text = dsp::lowerCase (t->title + " " + t->artist + " " + t->genre);
        if (! std::all_of (words.begin(), words.end(), [&] (auto& w) { return text.find (w) != std::string::npos; })) continue;
        const auto fit = from != nullptr ? 100 - 5 * std::abs ((float) (t->fileBpm - from->fileBpm)) : 0;
        found.items.push_back ({ t, fit, from != nullptr ? "tempo close" : "" });
    }

    found.total = (int) found.items.size();
    if (q.sort == library::SortBy::fit) std::stable_sort (found.items.begin(), found.items.end(), [] (auto& a, auto& b) { return a.fit > b.fit; });
    found.items.erase (found.items.begin(), found.items.begin() + std::min (q.offset, found.total));
    if (q.limit > 0 && (int) found.items.size() > q.limit) found.items.resize ((std::size_t) q.limit);
    return found;
}

std::vector<LogEntry> FakeHost::eventsSince (std::uint64_t n) const
{
    const std::lock_guard lock (mutex);
    std::vector<LogEntry> result;
    for (auto& e : events) if (e.number > n) result.push_back (e);
    return result;
}

//==============================================================================
std::uint64_t FakeHost::connect (std::string name, std::string client, Permission p)
{
    std::uint64_t id;
    { const std::lock_guard lock (mutex); id = ++lastConnection; }
    change ([&] (State& s) { AgentInfo a; a.connection = id; a.name = name; a.client = client; a.permission = p; s.agents.push_back (a); });
    log (Kind::agentJoined, name, "");
    return id;
}

void FakeHost::disconnect (std::uint64_t c)
{
    const auto name = actor (c).name;
    change ([c] (State& s) { std::erase_if (s.agents, [c] (auto& a) { return a.connection == c; }); });
    log (Kind::agentLeft, name, "");
}

Actor FakeHost::actor (std::uint64_t c) const
{
    const auto s = state();
    for (auto& a : s->agents) if (a.connection == c) return { a.name, s->mode == Mode::handsOn ? std::min (a.permission, Permission::suggest) : a.permission, false, c };
    return { "gone", Permission::observe, false, c };
}

void FakeHost::noteActivity (std::uint64_t c, std::string doing, bool isWaiting)
{
    change ([&] (State& s) { for (auto& a : s.agents) if (a.connection == c) { a.doing = doing; a.isWaiting = isWaiting; } });
}

Status FakeHost::takeBooth (std::uint64_t c)
{
    const auto s = state();
    for (auto& a : s->agents) if (a.hasBooth && a.connection != c) return Error { a.name + " has the booth" };
    change ([c] (State& n) { for (auto& a : n.agents) if (a.connection == c) a.hasBooth = true; });
    return Ok {};
}

Status FakeHost::leaveBooth (std::uint64_t c)
{
    change ([c] (State& n) { for (auto& a : n.agents) if (a.connection == c) a.hasBooth = false; });
    return Ok {};
}

//==============================================================================
Status FakeHost::publish (plan::SetPlan plan, Revision r)
{
    {
        const std::lock_guard lock (mutex);
        const auto compiled = plan::compile (plan, shelf, {});
        if (! compiled) return compiled.error();

        auto next = std::make_shared<State> (*current);
        r.number = next->revision + 1;
        r.at = now();
        next->revision = r.number;
        next->plan = versions[r.number] = std::make_shared<const plan::SetPlan> (std::move (plan));
        next->timeline = compiled->timeline;
        next->history.push_back (r);
        std::erase_if (next->reports, [&] (auto& known) { return next->plan->mix (known.first) == nullptr; });
        current = std::move (next);
    }
    log (Kind::edited, r.author, "r" + std::to_string (r.number) + " " + r.label);
    return Ok {};
}

Result<EditedPlan> FakeHost::tryScript (const EditRequest& r) const
{
    ScriptEdit e { *current->plan, shelf, r.script, r.by.name, r.why };
    if (current->mode != Mode::idle) { e.timeline = current->timeline.get(); e.fenceBeat = fence().beat; }
    e.shiftIfLate = r.shiftIfLate;

    if (r.base && *r.base < current->revision)
    {
        for (int n = std::max (1, *r.base) + 1; n <= current->revision; ++n)
        {
            const auto& author = current->history[(std::size_t) n - 1].author;
            if (author == r.by.name) continue;
            const auto theirs = changesBetween (*versions.at (n - 1), *versions.at (n));
            e.byOthers.insert (e.byOthers.end(), theirs.begin(), theirs.end());
            e.others += (e.others.empty() ? "" : ", ") + author + " in r" + std::to_string (n);
        }
    }
    return control::edit (e);
}

Result<EditResult> FakeHost::edit (const EditRequest& r)
{
    const std::lock_guard lock (mutex);
    const auto edited = tryScript (r);
    if (! edited) return edited.error();
    EditResult result;
    for (auto& c : edited->changes) result.changes.push_back (c.text);
    result.notices = edited->notices;

    if (r.how == EditRequest::How::check) return result;
    if (r.how == EditRequest::How::propose)
    {
        result.proposal = nextProposal++;
        change ([&] (State& s) { s.proposals.push_back ({ result.proposal, r.by.name, r.label, r.why, r.script, s.revision, std::make_shared<const plan::SetPlan> (edited->plan), nullptr }); });
        log (Kind::proposal, r.by.name, refOf ('p', result.proposal) + " " + r.label);
        return result;
    }

    if (r.by.permission < Permission::perform) return Error { "the session doesn't allow that" };       // the tools should have seen to it
    if (const auto status = publish (edited->plan, { 0, r.by.name, r.label, r.why, r.script }); ! status) return status.error();
    result.revision = current->revision;
    return result;
}

EditResult FakeHost::editAsPerson (const std::string& script)
{
    const auto result = edit ({ script, "By hand", "", {}, {} });
    if (! result) throw std::runtime_error (result.error().message);
    return *result;
}

Status FakeHost::undo (const Actor& by)
{
    const std::lock_guard lock (mutex);
    const auto& last = current->history.back();
    if (last.number == 1) return Error { "there is nothing to undo" };
    if (! by.isPerson && last.author != by.name) return Error { "the latest change, r" + std::to_string (last.number) + ", was made by " + last.author };
    Revision r { 0, by.name, "Undo " + last.label };
    r.undoes = last.number;
    undone.push_back (last.number);
    return publish (*versions.at (last.number - 1), r);
}

Status FakeHost::redo (const Actor& by)
{
    const std::lock_guard lock (mutex);
    if (undone.empty()) return Error { "there is nothing to do again" };
    const auto number = undone.back();
    undone.pop_back();
    return publish (*versions.at (number), { 0, by.name, "Redo " + current->history[(std::size_t) number - 1].label });
}

Status FakeHost::accept (int id, const Actor& by)
{
    const std::lock_guard lock (mutex);
    for (auto& p : current->proposals)
        if (p.id == id)
        {
            EditRequest r { p.script, p.label, p.why, by, {} };
            const auto done = edit (r);
            if (! done) return done.error();
            change ([id] (State& s) { std::erase_if (s.proposals, [id] (auto& x) { return x.id == id; }); });
            return Ok {};
        }
    return Error { "no such proposal" };
}

Status FakeHost::reject (int id, const Actor&)
{
    change ([id] (State& s) { std::erase_if (s.proposals, [id] (auto& x) { return x.id == id; }); });
    return Ok {};
}

Status FakeHost::start (const Actor& by)
{
    if (state()->mode != Mode::idle) return Error { "a set is running already" };
    change ([] (State& s) { s.mode = Mode::playing; });
    log (Kind::setBegan, by.name, "");
    return Ok {};
}

Status FakeHost::stop (const Actor& by)
{
    if (state()->mode == Mode::idle) return Error { "no set is running" };
    change ([] (State& s) { s.mode = Mode::idle; });
    log (Kind::setEnded, by.name, "");
    return Ok {};
}

Status FakeHost::pause (bool on, const Actor&)
{
    if (state()->mode != (on ? Mode::playing : Mode::paused)) return Error { on ? "no set is playing" : "the set isn't paused" };
    change ([on] (State& s) { s.mode = on ? Mode::paused : Mode::playing; });
    return Ok {};
}

Status FakeHost::record (bool on, const Actor&)                     { change ([on] (State& s) { s.isRecording = on; }); return Ok {}; }
Status FakeHost::skipToNext (const Actor& by, const std::string& s) { log (Kind::edited, by.name, "skip " + s); return Ok {}; }
Status FakeHost::keepPlaying (int bars, const Actor& by)            { log (Kind::edited, by.name, "hold " + std::to_string (bars)); return Ok {}; }
void FakeHost::setGoal (std::string t)                              { change ([&] (State& s) { s.goal = t; }); }
void FakeHost::setNotes (std::string t)                             { change ([&] (State& s) { s.notes = t; }); }
void FakeHost::say (const Actor& by, std::string t)                 { log (Kind::said, by.name, std::move (t)); }

Status FakeHost::answerRequest (int id, std::string t)
{
    change ([&] (State& s) { for (auto& r : s.requests) if (r.id == id) r.answer = t; });
    return Ok {};
}

//==============================================================================
int FakeHost::startJob (std::string what)
{
    int id;
    { const std::lock_guard lock (mutex); id = nextJob++; }
    change ([&] (State& s) { Job j; j.id = id; j.what = what; s.jobs.push_back (j); });
    return id;
}

int FakeHost::import (std::string folder, const Actor&)             { return startJob ("import " + folder); }
int FakeHost::analyze (std::vector<TrackId> t, const Actor&)        { return startJob ("analyze " + std::to_string (t.size()) + " tracks"); }
int FakeHost::separate (std::vector<TrackId> t, const Actor&)       { return startJob ("stems of " + std::to_string (t.size()) + " tracks"); }
int FakeHost::exportSet (std::string file, const Actor&)            { return startJob ("export " + file); }
void FakeHost::cancelJob (int id)                                   { change ([id] (State& s) { std::erase_if (s.jobs, [id] (auto& j) { return j.id == id; }); }); }

Result<critic::Audition> FakeHost::audition (critic::Spot spot, const std::string& script, const KeepGoing& keepGoing)
{
    ++auditions;
    plan::SetPlan plan;
    {
        const std::lock_guard lock (mutex);
        plan = *current->plan;
        if (! script.empty())
        {
            const auto edited = control::edit ({ plan, shelf, script, "x", "" });
            if (! edited) return edited.error();
            plan = edited->plan;
        }
    }

    for (int i = 0; i < 20; ++i)
    {
        if (! keepGoing (i / 20.0)) return Error { "canceled" };
        std::this_thread::sleep_for (std::chrono::duration<double> (auditionSeconds / 20));
    }

    const int id = spot.mix;
    if (const auto* layer = plan.layer (spot.layer))
    {
        critic::Audition a;
        a.report.findings.push_back ({ "balance", critic::Finding::Level::warning, layer->gainDb, "it is too quiet", 0, 4, "l1.gain = 3" });
        a.report.score = 80 + layer->gainDb;
        return a;
    }

    const auto* mix = plan.mix (id);
    if (mix == nullptr) return Error { "there is no x" + std::to_string (id) };
    const auto compiled = plan::compile (plan, shelf, {});
    if (! compiled) return compiled.error();

    critic::Audition a;
    a.timeline = compiled->timeline;
    a.firstBar = -8;
    a.report.mix = id;
    const auto from = shelf.find (plan.item (mix->from)->track), to = shelf.find (plan.item (mix->to)->track);

    // What anybody can count: bars in which both sing.
    double clash = 0, first = -1;
    for (int bar = 0; bar < (int) mix->bars; ++bar)
    {
        const auto sings = [&] (const Track& t, double at, const std::vector<plan::Lane>& lanes)
        {
            for (auto& l : lanes) if (l.param == "vocals" && l.curve.valueAt (bar + 0.5) < 0.05f) return false;
            return std::any_of (t.analysis->vocals.begin(), t.analysis->vocals.end(), [&] (auto& v) { return (at + bar) * 4 < v.end && (at + bar + 1) * 4 > v.start; });
        };
        if (sings (*from, mix->atBar, mix->outLanes) && sings (*to, mix->inBar, mix->inLanes)) { ++clash; if (first < 0) first = bar; }
    }

    using Level = critic::Finding::Level;
    if (clash > 0) a.report.findings.push_back ({ "vocal clash", Level::fault, clash, "both sing for " + dsp::printNumber (clash, 1) + " bars, from bar " + dsp::printNumber (first + 1, 0), first, first + clash, "turn out.vocals off at " + dsp::printNumber (first + 1, 0) });
    a.report.findings.push_back ({ "loudness step", Level::warning, -3.1, "it dips by 3.1 dB at bar 9", 8, 9, "let in.low open earlier" });
    a.report.findings.push_back ({ "beat offset", Level::fine, 2, "2 ms", 0, 0, "" });
    a.report.score = (float) (90 - 10 * clash);
    for (int bar = -8; bar < (int) mix->bars + 8; ++bar) a.report.energyPerBar.push_back ((float) (6 + 2 * std::sin (bar / 6.0)));
    return a;
}

Result<std::vector<Session::Suggestion>> FakeHost::suggest (int item, TrackId to, const std::string&, int count, const KeepGoing& keepGoing)
{
    if (! keepGoing (0.5)) return Error { "canceled" };
    std::vector<Session::Suggestion> all;
    const auto name = refOf ('t', to != 0 ? to : 90);
    for (const auto* style : { "bass swap", "echo out", "cut", "long blend", "drum bridge" })
        if ((int) all.size() < count)
            all.push_back ({ "mix(" + refOf ('i', item) + ", " + name + ", style='" + style + "')", "no clash", 90.0f - 5.0f * (float) all.size() });
    return all;
}

std::function<void()> FakeHost::listen (std::function<void()> f)
{
    const std::lock_guard lock (mutex);
    const auto id = ++lastListener;
    listeners[id] = std::move (f);
    return [this, id] { const std::lock_guard l (mutex); listeners.erase (id); };
}
}
