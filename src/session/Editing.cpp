#include "SessionImpl.h"
#include "control/script/ScriptEdit.h"
#include "control/script/Values.h"
#include "dsp/core/Numbers.h"
#include "session/plan/Merge.h"
#include <algorithm>
#include <cmath>

namespace spritz::session
{
using control::refOf;

namespace
{
constexpr std::size_t mostProposals = 20, shownHistory = 300;

std::string shortened (std::string text, std::size_t most)
{
    if (text.size() <= most) return text;
    while (most > 0 && (text[most] & 0xc0) == 0x80) --most;         // not in the middle of a character
    return text.substr (0, most) + "...";
}
}

Status mustBe (const Actor& by, Permission needed, const char* what)
{
    if (by.isPerson || by.permission >= needed) return Ok {};
    return Error { std::string ("you may not ") + what + ": your permission is '" + (by.permission == Permission::observe ? "observe" : by.permission == Permission::suggest ? "suggest" : "perform")
                   + "', and it needs '" + (needed == Permission::suggest ? "suggest" : needed == Permission::perform ? "perform" : "full") + "'. Only a person can change that" };
}

std::string trackName (const TrackSource& tracks, TrackId id)
{
    const auto track = tracks.find (id);
    if (track == nullptr) return refOf ('t', id);
    return "\"" + track->title + "\"" + (track->artist.empty() ? "" : " by " + track->artist);
}

//==============================================================================
Session::Impl::Change::Change (Impl& i) : impl (i), lock (i.mutex)      { ++impl.nesting; }

Session::Impl::Change::~Change()
{
    if (--impl.nesting > 0 || ! impl.isDirty) return;
    impl.isDirty = false;
    impl.now.revision = impl.history.last();
    impl.now.history = impl.history.latest (shownHistory);
    impl.now.lastEvent = impl.events.last();
    auto next = std::make_shared<const State> (impl.now);
    { const std::lock_guard l (impl.publishedMutex); impl.published.swap (next); }
    impl.hasNews = true;
}

std::shared_ptr<const State> Session::Impl::state() const
{
    const std::lock_guard lock (publishedMutex);
    return published;
}

std::uint64_t Session::Impl::log (Kind kind, std::string who, std::string text)
{
    touch();
    return events.add (kind, std::move (who), std::move (text));
}

//==============================================================================
Result<control::EditedPlan> Session::Impl::evaluate (const Wanted& w, double laterSeconds) const
{
    control::ScriptEdit e { *now.plan, stage.tracks(), w.script, w.author, w.why };
    e.shiftIfLate = w.shiftIfLate;

    if (stage.isRunning())
    {
        const auto fence = std::max (stage.fence(), stage.now() + (Frame) (laterSeconds * engine.config().sampleRate));
        e.timeline = now.timeline.get();
        e.fenceBeat = stage.beatAt (fence);
    }

    if (w.base)
    {
        if (*w.base > history.last()) return Error { "there is no r" + std::to_string (*w.base) + " yet; the plan is at r" + std::to_string (history.last()) };
        const auto others = history.since (*w.base, w.reader);
        if (! others) return others.error();
        e.byOthers = others->changes;
        e.others = others->names;
    }

    return control::edit (e);
}

Result<EditResult> Session::Impl::edit (const EditRequest& r)
{
    using How = EditRequest::How;
    const auto needed = r.how == How::apply ? Permission::perform : r.how == How::propose ? Permission::suggest : Permission::observe;
    if (const auto allowed = mustBe (r.by, needed, r.how == How::propose ? "propose changes" : "change the plan"); ! allowed) return allowed.error();

    const Change change (*this);
    const Wanted wanted { r.script, r.by.name, r.why, r.by.name, r.base, r.shiftIfLate };
    auto edited = evaluate (wanted);
    if (! edited) return edited.error();

    if (auto loading = checkLoading (edited->plan); ! loading)
    {
        if (! r.shiftIfLate) return loading.error();
        edited = evaluate (wanted, sounds.expectedSeconds() + 2);
        if (! edited) return edited.error();
        if (loading = checkLoading (edited->plan); ! loading) return loading.error();
    }

    EditResult result;
    result.notices = std::move (edited->notices);
    for (auto& c : edited->changes) result.changes.push_back (c.text);
    const auto label = shortened (! r.label.empty() ? r.label : result.changes.empty() ? "Nothing changed" : result.changes.front(), 80);

    if (r.how == How::apply)
    {
        if (areSame (edited->plan, *now.plan))
        {
            result.revision = history.last();
            result.notices.push_back ("nothing is different, so there is no new revision");
            return result;
        }

        if (const auto done = commit (std::move (edited->plan), { 0, r.by.name, label, r.why, r.script }, &result.notices); ! done) return done.error();
        result.revision = history.last();
        return result;
    }

    const auto compiled = stage.prepare (edited->plan);
    if (! compiled) return compiled.error();
    result.notices.insert (result.notices.end(), compiled->notices.begin(), compiled->notices.end());
    if (r.how == How::check) return result;

    if (now.proposals.size() >= mostProposals) return Error { std::to_string (mostProposals) + " proposals are waiting for an answer already" };
    result.proposal = ++lastProposal;
    now.proposals.push_back ({ result.proposal, r.by.name, label, r.why, r.script, history.last(), std::make_shared<const plan::SetPlan> (std::move (edited->plan)), compiled->timeline });
    log (Kind::proposal, r.by.name, refOf ('p', result.proposal) + " " + label);
    return result;
}

//==============================================================================
Status Session::Impl::checkLoading (const plan::SetPlan& plan) const
{
    if (! stage.isRunning()) return Ok {};
    const auto isMissing = [&] (const plan::Item& i) { return sounds.find (i.track) == nullptr && now.plan->item (i.id) == nullptr; };
    if (std::none_of (plan.items.begin(), plan.items.end(), isMissing)) return Ok {};

    const auto compiled = stage.prepare (plan);
    if (! compiled) return compiled.error();

    for (auto& item : plan.items)
    {
        if (! isMissing (item)) continue;
        const auto* place = compiled->timeline->find (item.id);
        const double left = place != nullptr ? secondsUntil (place->start) : 1.0e9, needed = sounds.expectedSeconds();
        if (left < needed)
            return Error { refOf ('t', item.track) + " has to be loaded first, which takes up to " + dsp::printNumber (std::ceil (needed), 0) + " s, but " + refOf ('i', item.id)
                           + " would begin in " + dsp::printNumber (std::max (0.0, left), 0) + " s. Let it begin at a later phrase" };
    }

    return Ok {};
}

Status Session::Impl::commit (plan::SetPlan plan, Revision r, std::vector<std::string>* notices, bool isRedo)
{
    auto compiled = stage.play (plan);
    if (! compiled) return compiled.error();
    if (notices != nullptr) notices->insert (notices->end(), compiled->notices.begin(), compiled->notices.end());
    adopt (std::move (plan), *compiled, std::move (r), isRedo);
    return Ok {};
}

void Session::Impl::adopt (plan::SetPlan plan, const plan::Compiled& compiled, Revision r, bool isRedo)
{
    const auto before = now.plan;
    now.plan = std::make_shared<const plan::SetPlan> (std::move (plan));
    now.timeline = compiled.timeline;
    notLoaded = compiled.notLoaded;
    r.at = clock();

    const auto& revision = history.add (std::move (r), before, now.plan, isRedo);
    now.revision = revision.number;
    journal.note (revision, *now.plan);
    log (Kind::edited, revision.author, refOf ('r', revision.number) + " " + revision.label);

    if (now.autopilotIsPlaying && revision.author != "autopilot" && ! now.plan->items.empty() && ! now.plan->items.back().isAutomatic)
    {
        now.autopilotIsPlaying = false;
        log (Kind::autopilot, "autopilot", "hands back to " + revision.author);
    }

    forgetReports (*before, *now.plan);
    renewProposals();
    wantSounds();
}

void Session::Impl::forgetReports (const plan::SetPlan& before, const plan::SetPlan& after)
{
    const auto isSame = [] (const auto* a, const auto* b) { return a != nullptr && b != nullptr && *a == *b; };
    std::erase_if (now.reports, [&] (auto& known)
    {
        const auto *old = before.mix (known.first), *m = after.mix (known.first);
        return ! isSame (old, m) || ! isSame (before.item (m->from), after.item (m->from)) || ! isSame (before.item (m->to), after.item (m->to));
    });
}

//==============================================================================
/** Proposals are shown as they would come out now, so each is tried again on every new plan. */
void Session::Impl::renewProposals()
{
    std::erase_if (now.proposals, [&] (Proposal& p)
    {
        auto edited = evaluate ({ p.script, p.author, p.why, p.author, p.basedOn, true });
        auto compiled = edited ? stage.prepare (edited->plan) : Result<plan::Compiled> (edited.error());
        const bool isEmpty = edited && areSame (edited->plan, *now.plan);

        if (! compiled || isEmpty)
        {
            log (Kind::proposal, p.author, refOf ('p', p.id) + " no longer fits: " + shortened (isEmpty ? "the plan is like that already" : compiled.error().message, 200));
            return true;
        }

        p.result = std::make_shared<const plan::SetPlan> (std::move (edited->plan));
        p.timeline = compiled->timeline;
        p.basedOn = history.last();
        return false;
    });
}

Status Session::Impl::accept (int id, const Actor& by)
{
    if (const auto allowed = mustBe (by, Permission::perform, "accept proposals"); ! allowed) return allowed;

    const Change change (*this);
    const auto found = std::find_if (now.proposals.begin(), now.proposals.end(), [id] (auto& p) { return p.id == id; });
    if (found == now.proposals.end()) return Error { "there is no proposal p" + std::to_string (id) + " any more" };

    const auto proposal = *found;
    auto edited = evaluate ({ proposal.script, proposal.author, proposal.why, proposal.author, proposal.basedOn, true });
    if (! edited) return edited.error();
    if (const auto loading = checkLoading (edited->plan); ! loading)
    {
        edited = evaluate ({ proposal.script, proposal.author, proposal.why, proposal.author, proposal.basedOn, true }, sounds.expectedSeconds() + 2);
        if (! edited) return edited.error();
    }

    // Off the list first, since the new plan would find that it has nothing left to do.
    now.proposals.erase (found);
    if (const auto done = commit (std::move (edited->plan), { 0, by.name, proposal.label, proposal.why, proposal.script }); ! done)
    {
        now.proposals.push_back (proposal);
        return done;
    }
    log (Kind::proposal, by.name, refOf ('p', id) + " accepted");
    return Ok {};
}

Status Session::Impl::reject (int id, const Actor& by)
{
    const Change change (*this);
    const auto found = std::find_if (now.proposals.begin(), now.proposals.end(), [id] (auto& p) { return p.id == id; });
    if (found == now.proposals.end()) return Error { "there is no proposal p" + std::to_string (id) + " any more" };
    if (const auto allowed = mustBe (by, found->author == by.name ? Permission::suggest : Permission::perform, "reject the proposals of others"); ! allowed) return allowed;

    now.proposals.erase (found);
    log (Kind::proposal, by.name, refOf ('p', id) + " rejected");
    return Ok {};
}
}
