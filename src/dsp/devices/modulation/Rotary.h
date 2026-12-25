#pragma once

#include "Movement.h"
#include "dsp/delay/SincDelayLine.h"
#include "dsp/filter/BandLimiter.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/LinkwitzRiley.h"
#include "dsp/filter/Shelf.h"
#include "dsp/nonlinear/Drive.h"

namespace spritz::dsp::modulation
{
/** A speaker cabinet in which a horn for the highs and a drum for the lows turn, each at its own
    speed, in front of two microphones. What turns toward a microphone is higher, louder and
    brighter there. Some of it arrives later, off the walls. */
class Rotary final : public Movement
{
public:
    void prepare (double sampleRate, int latency) override;
    void reset (const Values&) override;
    void process (const Chunk&, const Values&) override;

    /** Where the horn and the drum point, in turns. */
    std::array<double, 2> angles() const        { return { rotors[0].turns, rotors[1].turns }; }

private:
    static constexpr std::size_t numPaths = 3;              // to each microphone: straight, and off two walls

    struct Rotor
    {
        double turns = 0, speed = 0;                        // speed in turns per second
        SincDelayLine line;
        Glides<2 * numPaths> facing;                        // cosine of the angle to each path
        std::array<Shelf, 2> shade;
    };

    void beginTick (const Values&);
    void setDrive (float amount);

    double sampleRate = 48000, darkening = 0, gain = 0, makeup = 1;
    int latency = 0;
    std::array<Rotor, 2> rotors;                            // horn, drum
    Drive tube;
    DcBlocker<double> blocker;
    LinkwitzRiley split;
    LinkwitzRiley::Coefficients splitShape;
    LinearSmoother push;
    TickValue width;
    BandLimiter filter;
    bool isFresh = true;
};
}
