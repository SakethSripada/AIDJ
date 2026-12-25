#pragma once

#include "critic/Scene.h"
#include "critic/measure/Spectra.h"

namespace spritz::critic
{
/** One side of a mix, measured beat by beat over the whole scene. */
struct SideLevels
{
    std::vector<Spectrum> heard;                // behind the fader
    std::vector<Spectrum> own;                  // what the recording has there, equally loud but not mixed
    double loudest = -14;                       // LUFS of its strongest section, measured like `own`
};

/** How loud everything is, beat by beat. Index 0 is Scene::firstBeat. */
struct Heard
{
    explicit Heard (const Scene&);

    const Scene& scene;
    SideLevels out, in;
    std::vector<Spectrum> master;
    double usualLow = 0;                        // energy below 150 Hz on a beat with kick or bass

    int beats() const                           { return (int) master.size(); }
    /** Of the mix, for an index. */
    double beatOf (int index) const             { return scene.firstBeat + index; }
    int indexOf (double beat) const;            // clamped into the scene

    /** The mean over some beats of the mix. */
    static Spectrum mean (const std::vector<Spectrum>&, int from, int to);
};
}
