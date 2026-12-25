#pragma once

#include "Invented.h"
#include "engine/Renderer.h"

/** Sounds with a known answer, and what to look for in what the engine makes of them. */
namespace spritz::plan::test
{
/** A short burst on every beat of a grid. */
AssetRef clicks (const BeatGrid&);

inline constexpr int notePeriod = 126;         // frames: 350 Hz

/** One low sine without an end: every step and every hole shows. */
AssetRef note (int stems = 1);

/** Four stems: a burst on every beat, and a sine for each of the others. That of the bass repeats after `period`
    frames, a multiple of 6, those of melody and voice after a half and a third of it. */
AssetRef band (const BeatGrid&, int period);

/** The same sound each time a track is asked for, as a cache would give it. */
CompileOptions playing (std::function<AssetRef (const Track&)> make, const TrackSource&, std::initializer_list<TrackId>);

engine::RenderResult rendered (const Compiled&, Frame from, Frame to);

/** Where the middle of the energy of a click near a frame is; -1 if nothing is heard there. */
double clickNear (const std::vector<float>&, Frame);

double levelOf (const std::vector<float>&, Frame from, Frame length);
}
