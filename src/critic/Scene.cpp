#include "critic/Scene.h"
#include "critic/MergedStems.h"
#include "plan/compile/Splice.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace spritz::critic
{
namespace
{
struct Subject
{
    plan::Mix mix;
    std::optional<plan::Item> layer;
    plan::Timeline::MixPlace place;
};

Result<Subject> subjectOf (const plan::SetPlan& plan, const plan::Timeline& timeline, Spot spot)
{
    if (spot.layer == 0)
    {
        const auto name = "x" + std::to_string (spot.mix);
        const auto *mix = plan.mix (spot.mix);
        if (mix == nullptr) return Error { "there is no mix " + name };
        const auto* place = timeline.findMix (spot.mix);
        if (place == nullptr) return Error { name + " isn't heard in this plan" };
        return Subject { *mix, {}, *place };
    }

    const auto name = "l" + std::to_string (spot.layer);
    const auto* layer = plan.layer (spot.layer);
    if (layer == nullptr) return Error { "there is no layer " + name };
    const auto* place = timeline.find (spot.layer);
    if (place == nullptr || place->endBeat <= place->startBeat) return Error { name + " isn't heard in this plan" };

    Subject s;
    s.mix.id = s.mix.to = layer->id;
    s.mix.from = layer->over;
    s.mix.atBar = layer->atBar;
    s.mix.inBar = layer->inBar;
    s.mix.bars = (place->endBeat - place->startBeat) / 4;
    s.mix.switchBar = 0;
    s.layer.emplace();
    s.layer->id = layer->id;
    s.layer->track = layer->track;
    s.layer->inBar = layer->inBar;
    s.layer->semitones = layer->semitones;
    s.layer->gainDb = layer->gainDb;
    s.layer->tempoRatio = layer->tempoRatio;
    s.place = { layer->id, place->startBeat, place->startBeat, place->endBeat, place->start, place->start, place->end };
    return s;
}

/** The bars to render, counted from the start of the mix. */
struct Window { double firstBar, lastBar; };

Window windowFor (const plan::Timeline& timeline, const plan::Timeline::MixPlace& mix, double around)
{
    const double before = std::floor (std::max (0.0, mix.startBeat - timeline.places.front().startBeat) / 4 + 1.0e-6);
    const double after = std::floor (std::max (0.0, timeline.endBeat - mix.endBeat) / 4 + 1.0e-6);
    const double wanted = std::max (1.0, std::ceil (around));
    return { -std::min (before, wanted), std::ceil ((mix.endBeat - mix.startBeat) / 4 - 1.0e-6) + std::min (after, wanted) };
}

Result<Side> sideOf (const plan::Item* item, int id, const plan::Compiled& compiled, const engine::RenderResult& sound, const TrackSource& tracks, AssetRef asset)
{
    Side side;
    side.item = item;
    side.place = compiled.timeline->find (id);
    if (side.item == nullptr || side.place == nullptr) return Error { "i" + std::to_string (id) + " isn't in the plan" };
    side.track = tracks.find (side.item->track);
    side.deck = side.place->deck;
    side.asset = std::move (asset);

    const auto& deck = sound.decks[(std::size_t) side.deck];
    if (! deck[0].empty()) side.sound = &deck;

    for (const auto& s : compiled.plan->decks[(std::size_t) side.deck])
        if (s.start < side.place->end && s.end > side.place->start && s.track == (std::uint64_t) side.item->track)
        {
            side.matching = s.gain;
            break;
        }

    return side;
}

/** Whether something in the plan needs the single stems of what is on a deck. */
bool movesStems (const engine::CompiledPlan& plan, int deck)
{
    return std::any_of (plan.lanes.begin(), plan.lanes.end(), [deck] (auto& lane)
    {
        const auto& info = engine::infoFor (lane.id);
        const bool isStemGain = lane.id.index >= (int) engine::DeckParam::drums && lane.id.index <= (int) engine::DeckParam::vocals;
        return lane.id.scope == deck && (isStemGain || info.unit == engine::ParamInfo::Unit::mask)
               && std::any_of (lane.points.begin(), lane.points.end(), [&] (auto& p) { return p.value != info.defaultValue; });
    });
}
}

double Side::trackBeatAt (double setBeat) const
{
    const double inside = std::clamp (setBeat, place->startBeat, place->endBeat);
    return place->trackBeatAt (inside) + (setBeat - inside) / item->tempoRatio;
}

double Side::sourceFrameAt (double setBeat, double sampleRate) const
{
    return analysis().grid.secondsAt (trackBeatAt (setBeat)) * sampleRate;
}

float Scene::value (engine::ParamId id, double beat) const
{
    const auto& lanes = compiled.plan->lanes;
    const auto found = std::find_if (lanes.begin(), lanes.end(), [id] (auto& l) { return l.id == id; });
    return found == lanes.end() || found->points.empty() ? engine::infoFor (id).defaultValue
                                                         : plan::laneValueAt (found->points, (Frame) std::llround (tempo().frameAt (start + beat)));
}

float Scene::value (const Side& side, engine::DeckParam p, double beat) const   { return value (engine::deckParam (side.deck, p), beat); }
float Scene::effect (const Side& side, engine::Fx fx, double beat) const        { return value (engine::fxAmount (side.deck, fx), beat); }

Result<std::unique_ptr<Scene>> renderScene (const AuditionRequest& request, const Sources& sources, const std::function<bool (double)>& keepGoing)
{
    const auto& plan = request.plan;
    // Where everything is doesn't depend on sound, so only what is heard here has to be loaded.
    const auto layout = plan::compile (plan, sources.tracks, {});
    if (! layout) return layout.error();
    auto subject = subjectOf (plan, *layout->timeline, request.spot);
    if (! subject) return subject.error();
    const auto place = subject->place;

    constexpr double preRoll = 8;
    const auto window = windowFor (*layout->timeline, place, request.barsAround);
    const auto& tempo = layout->timeline->tempo;
    const auto from = (Frame) std::llround (tempo.frameAt (place.startBeat + window.firstBar * 4));
    const auto to = (Frame) std::llround (tempo.frameAt (place.startBeat + window.lastBar * 4));

    std::map<TrackId, AssetRef> sounds, played;
    std::map<TrackId, bool> needsStems;
    for (const auto& p : layout->timeline->places)
        if (p.end > from - (Frame) (preRoll * tempo.sampleRate()) && p.start < to)
        {
            if (! sounds.contains (p.track)) sounds[p.track] = sources.asset (p.track);
            if (sounds[p.track] == nullptr) return Error { "the sound of t" + std::to_string (p.track) + " can't be loaded" };
            needsStems[p.track] = needsStems[p.track] || movesStems (*layout->plan, p.deck);
        }
    for (const auto& [id, sound] : sounds) played[id] = sound->stems() == 1 || needsStems[id] ? sound : std::make_shared<MergedStems> (sound);

    plan::CompileOptions options;
    options.asset = [&] (TrackId id) { const auto found = played.find (id); return found != played.end() ? found->second : nullptr; };
    options.sample = sources.sample;
    auto compiled = plan::compile (plan, sources.tracks, options);
    if (! compiled) return compiled.error();

    int decks = 1;
    for (const auto& p : compiled->timeline->places) decks = std::max (decks, p.deck + 1);

    engine::RenderRequest render;
    render.plan = compiled->plan;
    render.config.decks = decks;
    render.from = from;
    render.to = to;
    render.withDecks = true;
    render.preRollSeconds = preRoll;

    const auto progress = [&] (double part) { return ! keepGoing || keepGoing (0.9 * part); };
    auto scene = std::unique_ptr<Scene> (new Scene { plan, std::move (subject->mix), std::move (subject->layer), std::move (*compiled), engine::render (render, progress), {}, {} });
    if (scene->sound.wasCanceled) return Error { "canceled" };

    const auto side = [&] (int id) -> Result<Side>
    {
        const auto* item = scene->layer && scene->layer->id == id ? &*scene->layer : plan.item (id);
        return sideOf (item, id, scene->compiled, scene->sound, sources.tracks, item != nullptr ? sounds[item->track] : nullptr);
    };
    const auto out = side (scene->mix.from), in = side (scene->mix.to);
    if (! out) return out.error();
    if (! in) return in.error();
    scene->out = *out;
    scene->in = *in;
    scene->start = place.startBeat;
    scene->change = place.switchBeat - place.startBeat;
    scene->end = place.endBeat - place.startBeat;
    scene->firstBeat = (int) std::lround (window.firstBar * 4);
    scene->beats = (int) std::lround ((window.lastBar - window.firstBar) * 4);
    return scene;
}
}
