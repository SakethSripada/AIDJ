#include "SessionImpl.h"
#include "control/script/MixPlaces.h"
#include "control/script/Values.h"
#include "plan/Styles.h"
#include "session/plan/Cuts.h"
#include "session/plan/Merge.h"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>

namespace spritz::session
{
using control::refOf;

namespace
{
/** "2026-12-24 21.05": can be part of a file's name on every system. */
std::string dateAndTime (std::int64_t unixMs)
{
    const auto seconds = (std::time_t) (unixMs / 1000);
    std::tm local {};
   #if defined (_WIN32)
    localtime_s (&local, &seconds);
   #else
    localtime_r (&seconds, &local);
   #endif
    char text[32];
    return { text, std::strftime (text, sizeof (text), "%Y-%m-%d %H.%M", &local) };
}
}

const plan::Timeline::Place* Session::Impl::placeAt (Frame f) const
{
    if (now.timeline == nullptr) return nullptr;
    const plan::Timeline::Place* last = nullptr;
    for (auto& p : now.timeline->places) if (! p.isLayer && p.start <= f) last = &p;
    return last;
}

double Session::Impl::barAtFence (const plan::Timeline::Place& p) const    { return p.trackBeatAt (stage.beatAt (stage.fence())) / 4; }

double Session::Impl::secondsUntil (Frame f) const
{
    return (double) (f - stage.now()) / engine.config().sampleRate;
}

//==============================================================================
Status Session::Impl::start (const Actor& by)
{
    if (const auto allowed = mustBe (by, Permission::perform, "start the set"); ! allowed) return allowed;
    const Change change (*this);
    if (now.mode == Mode::paused) return Error { "the set is paused; resume it instead" };
    if (now.mode != Mode::idle) return Error { "a set is running already" };
    if (now.plan->items.empty() && (! now.autopilotIsOn || library->size() == 0) && ! audibleDeck())
        return Error { library->size() == 0 ? "the plan is empty, and so is the library: import music first" : "the plan is empty: add a track, or let the autopilot choose" };

    setName = dateAndTime (clock());
    begun.clear();
    toldAt.clear();
    toldRunway = false;
    now.mode = Mode::playing;
    log (Kind::setBegan, by.name, setName);
    journal.note (now, setName);

    // What somebody is playing already becomes the beginning of the set.
    if (audibleDeck()) { now.mode = Mode::handsOn; joinIsDue = true; }
    else launchIsDue = true;

    wantSounds();
    tryLaunch();
    return Ok {};
}

void Session::Impl::tryLaunch()
{
    if (! launchIsDue) return;

    if (now.plan->items.empty())
    {
        if (now.autopilotIsOn) think (0);
        return;
    }

    const auto& first = now.plan->items.front();
    if (const auto problem = sounds.problem (first.track))
    {
        complain (refOf ('i', first.id), trackName (*library, first.track) + " can't be loaded and is left out: " + *problem);
        auto without = *now.plan;
        without.items.erase (without.items.begin());
        tidy (without, stage.tracks());
        Revision r;
        r.author = "autopilot";
        r.label = "Leave out " + refOf ('i', first.id);
        if (! commit (std::move (without), std::move (r))) launchIsDue = false;
        return;
    }
    if (sounds.find (first.track) == nullptr) return;

    const auto compiled = stage.launch (*now.plan, stage.soonest());
    launchIsDue = false;
    if (! compiled)
    {
        now.mode = Mode::idle;
        log (Kind::problem, "", "the set can't begin: " + compiled.error().message);
        return;
    }

    now.timeline = compiled->timeline;
    notLoaded = compiled->notLoaded;
    touch();
    renewProposals();
}

Status Session::Impl::stop (const Actor& by)
{
    if (const auto allowed = mustBe (by, Permission::perform, "stop the set"); ! allowed) return allowed;
    const Change change (*this);
    if (now.mode == Mode::idle) return Error { "no set is running" };

    if (now.mode == Mode::paused) engine.send ({ engine::Pause { false } });
    stage.stop (now.mode == Mode::paused ? 0.05 : 2);
    launchIsDue = joinIsDue = false;
    handover.reset();
    now.mode = Mode::idle;
    now.giveBackBeat = -1;
    now.autopilotIsPlaying = false;
    notePlayed (played.finish (*library, setName));
    journal.close();
    log (Kind::setEnded, by.name, setName);

    // From now on the plan is one for the next time, and begins at 0.
    if (const auto compiled = stage.prepare (*now.plan)) now.timeline = compiled->timeline;
    return Ok {};
}

Status Session::Impl::pause (bool on, const Actor& by)
{
    if (const auto allowed = mustBe (by, Permission::perform, on ? "pause the set" : "let the set go on"); ! allowed) return allowed;
    const Change change (*this);
    if (now.mode != (on ? Mode::playing : Mode::paused)) return Error { ! on ? "the set isn't paused" : now.mode == Mode::handsOn ? "a person is playing by hand" : "no set is playing" };

    if (stage.isRunning()) engine.send ({ engine::Pause { on } });
    else if (! on) launchIsDue = true;                      // the rest of a set that the program was thrown out of
    now.mode = on ? Mode::paused : Mode::playing;
    log (Kind::said, by.name, on ? "paused the set" : "let the set go on");
    return Ok {};
}

/** After a crash: the same plan from where the music was. It waits, since the room may have moved on. */
void Session::Impl::restore()
{
    const auto memory = journal.found();
    now.goal = memory.goal;
    now.notes = memory.notes;
    now.houseRules = memory.houseRules;
    now.autopilotIsOn = memory.autopilotIsOn;
    now.requests = memory.requests;
    now.openFolders = memory.openFolders;
    lastProposal = memory.lastProposal;
    lastJob = memory.lastJob;
    setName = memory.set;
    events.continueFrom (memory.lastEvent + 1000);          // some may have come after it was written down
    for (auto& r : memory.history) history.remember (r);
    if (memory.plan != nullptr) now.plan = memory.plan;

    if (memory.position && now.plan->item (memory.position->item) != nullptr)
    {
        // Half a phrase again is better than a start in the middle of one.
        const double bar = std::max (now.plan->item (memory.position->item)->inBar, std::floor (memory.position->bar / 4) * 4);
        auto rest = restOf (*now.plan, memory.position->item, bar, bar - now.plan->item (memory.position->item)->inBar);
        tidy (rest, stage.tracks());
        now.plan = std::make_shared<const plan::SetPlan> (std::move (rest));

        Revision r;
        r.author = "autopilot";
        r.label = "Go on after the program was interrupted";
        r.at = clock();
        journal.note (history.add (std::move (r), nullptr, nullptr), *now.plan);
        now.mode = Mode::paused;
        log (Kind::problem, "", "the program ended while the set was running. It can go on from " + trackName (*library, now.plan->items.front().track));
    }

    if (auto compiled = stage.prepare (*now.plan)) now.timeline = compiled->timeline;
    else
    {
        // Such as when its tracks have been removed from the library meanwhile.
        log (Kind::problem, "", "the last plan can't be used any more: " + compiled.error().message);
        now.plan = std::make_shared<const plan::SetPlan>();
        now.timeline = std::make_shared<const plan::Timeline>();
        now.mode = Mode::idle;
    }
}

//==============================================================================
Status Session::Impl::skipToNext (const Actor& by, std::string_view style)
{
    if (const auto allowed = mustBe (by, Permission::perform, "skip"); ! allowed) return allowed;
    const Change change (*this);
    if (now.mode != Mode::playing || ! stage.isRunning()) return Error { "no set is playing" };
    if (! style.empty() && plan::findStyle (style) == nullptr) return Error { "there is no style '" + std::string (style) + "'" };

    const auto* place = placeAt (stage.fence());
    if (place == nullptr || now.plan->item (place->id) == nullptr) return Error { "nothing plays yet" };
    if (const auto* into = now.timeline->findMix (now.plan->mixInto (place->id) != nullptr ? now.plan->mixInto (place->id)->id : 0); into != nullptr && into->end > stage.fence())
        return Error { trackName (*library, place->track) + " is coming in already" };

    auto plan = *now.plan;
    const auto track = stage.tracks().find (place->track);
    if (track == nullptr) return Error { refOf ('t', place->track) + " isn't in the library any more" };

    if (plan.after (place->id) == nullptr)
    {
        const auto step = autopilot->next (plan, wish(), barAtFence (*place), 0);
        if (! step) return step.error();
        plan.items.push_back (step->item);
        plan.mixes.push_back (step->mix);
        plan.nextId += 2;
    }

    // The next track may not be in memory yet, and then there is no use in hurrying.
    const auto next = plan.after (place->id)->track;
    const double wait = sounds.find (next) != nullptr ? 0 : sounds.expectedSeconds() + 1;
    const auto from = std::max (stage.fence(), stage.now() + (Frame) (wait * engine.config().sampleRate));
    const double bar = place->trackBeatAt (stage.beatAt (from)) / 4;

    auto& item = *plan.item (place->id);
    auto& mix = *plan.mix (plan.mixOutOf (item.id)->id);
    const double end = control::endBarOf (item, *track);
    const auto phrase = control::phraseFrom (*track, bar);
    mix.atBar = phrase && *phrase - bar <= 16 && *phrase + 4 <= end ? *phrase : std::ceil (bar);

    if (const auto* wanted = style.empty() ? nullptr : plan::findStyle (style))
    {
        mix.style = wanted->name;
        mix.bars = wanted->usualBars;
        mix.switchBar = std::round (wanted->usualBars * wanted->switchAt);
    }

    const double bars = std::clamp (std::min (mix.bars, 16.0), 0.0, std::max (0.0, end - mix.atBar));
    mix.switchBar = mix.bars > 0 ? std::round (mix.switchBar * bars / mix.bars) : 0;
    mix.bars = bars;
    mix.author = by.name;

    // Loops and jumps that would come before the mix only hold it up.
    std::erase_if (item.loops, [&] (auto& l) { return l.bar >= bar; });
    std::erase_if (item.skips, [&] (auto& s) { return s.fromBar >= bar; });

    if (auto applied = plan::applyStyle (mix, plan, stage.tracks()); ! applied)
    {
        if (! style.empty()) return applied;
        mix.style = "echo out";                             // needs little room, and suits everything
        if (! plan::applyStyle (mix, plan, stage.tracks())) mix.style.clear();
    }

    Revision r;
    r.author = by.name;
    r.label = "Skip to " + trackName (*library, next);
    return commit (std::move (plan), std::move (r));
}

Status Session::Impl::keepPlaying (int bars, const Actor& by)
{
    if (const auto allowed = mustBe (by, Permission::perform, "make a track longer"); ! allowed) return allowed;
    if (bars < 1 || bars > 512) return Error { "a track can be kept for 1 to 512 bars more" };
    const Change change (*this);
    if (! stage.isRunning() || now.mode == Mode::handsOn) return Error { "no set is playing" };

    const auto* place = placeAt (stage.fence());
    auto plan = *now.plan;
    if (place == nullptr || ! autopilot::Autopilot::extend (plan, stage.tracks(), barAtFence (*place), bars, place->id))
        return Error { "nothing plays that could be made longer" };

    Revision r;
    r.author = by.name;
    r.label = "Stay on " + trackName (*library, place->track) + " for " + std::to_string (bars) + " bars more";
    return commit (std::move (plan), std::move (r));
}

Status Session::Impl::record (bool on, const Actor& by)
{
    if (const auto allowed = mustBe (by, Permission::perform, "record"); ! allowed) return allowed;
    const Change change (*this);
    if (on == audio.isRecording()) return Error { on ? "it is being recorded already" : "nothing is being recorded" };

    if (! on)
    {
        const auto done = audio.stopRecording();
        now.isRecording = false;
        touch();
        if (const auto dropped = audio.droppedFrames(); dropped > 0) log (Kind::problem, "", "the disk was too slow, so " + std::to_string (dropped * 1000 / (Frame) engine.config().sampleRate) + " ms of the recording are silent");
        return done;
    }

    const auto& wanted = recordingFolder.empty() ? options.recordingFolder : recordingFolder;
    if (wanted.empty()) return Error { "no folder for recordings is set" };
    const std::filesystem::path folder (std::u8string (wanted.begin(), wanted.end()));
    std::error_code problem;
    std::filesystem::create_directories (folder, problem);

    const auto name = "Spritz DJ " + dateAndTime (clock());
    const std::string extension = recordsFlac ? ".flac" : ".wav";
    auto file = folder / (name + extension);
    for (int i = 2; std::filesystem::exists (file, problem); ++i) file = folder / (name + " " + std::to_string (i) + extension);
    const auto text = file.u8string();
    const std::string path (text.begin(), text.end());

    if (const auto began = audio.startRecording (path); ! began) return began;
    now.isRecording = true;
    now.recordingFile = path;
    touch();
    return Ok {};
}
}
