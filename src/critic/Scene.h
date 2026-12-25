#pragma once

#include "critic/Critic.h"
#include <optional>

namespace spritz::critic
{
/** One of the two tracks of a mix, as it was rendered. */
struct Side
{
    const plan::Item* item = nullptr;
    TrackRef track;
    const plan::Timeline::Place* place = nullptr;
    int deck = 0;
    const engine::RenderResult::Stereo* sound = nullptr;    // after the fader; null if it was never heard
    AssetRef asset;                                         // the recording
    float matching = 1;                                     // the gain that makes tracks equally loud

    const TrackAnalysis& analysis() const                   { return *track->analysis; }
    bool hasStems() const                                   { return asset != nullptr && asset->stems() == numStems; }
    bool isThereAt (double setBeat) const                   { return setBeat >= place->startBeat - 1.0e-6 && setBeat < place->endBeat - 1.0e-6; }
    /** The beat of the track that is heard at a beat of the set, or would be if it had started earlier or gone on. */
    double trackBeatAt (double setBeat) const;
    double sourceFrameAt (double setBeat, double sampleRate) const;
};

/** A stretch of a set around one mix or layer: what was planned and what came out. Beats and bars count from the
    start of the mix, and are negative before it. */
struct Scene
{
    const plan::SetPlan& plan;
    plan::Mix mix;                              // for a layer one that brings it in at once, over an item that stays
    std::optional<plan::Item> layer {};         // what lies on top, as if it were an item
    plan::Compiled compiled;
    engine::RenderResult sound;
    Side out, in;

    double start = 0;                           // beat of the set at which the mix begins
    double change = 0, end = 0;                 // beats of the mix
    int firstBeat = 0, beats = 0;               // what was rendered, always whole bars

    bool isLayer() const                        { return layer.has_value(); }
    const TempoMap& tempo() const               { return compiled.timeline->tempo; }
    double rate() const                         { return sound.sampleRate; }
    int lastBeat() const                        { return firstBeat + beats; }
    int bars() const                            { return beats / 4; }

    /** Index into the rendered sound. */
    double frameAt (double beat) const          { return tempo().frameAt (start + beat) - (double) sound.from; }
    double beatAt (double frame) const          { return tempo().beatAt (frame + (double) sound.from) - start; }

    /** What the plan does to a parameter of a side. */
    float value (const Side&, engine::DeckParam, double beat) const;
    float effect (const Side&, engine::Fx, double beat) const;
    float value (engine::ParamId, double beat) const;
};

/** Compiles what is needed, loads the sound for it and renders. */
Result<std::unique_ptr<Scene>> renderScene (const AuditionRequest&, const Sources&, const std::function<bool (double)>& keepGoing);
}
