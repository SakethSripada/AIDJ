#include "engine/mixer/fx/Reverb.h"

namespace spritz::engine::mix
{
namespace rev = dsp::reverb;

Reverb::Reverb (double rate) : sampleRate (rate)
{
    sent.fill (-1000);
    device.setParameter (rev::mix, 100);
    device.setParameter (rev::predelay, 20);        // the hit stands clear before the hall answers
    device.setParameter (rev::lowDecay, 0.8f);
    device.setParameter (rev::output, 4);           // about 4 dB under the track at full amount
    device.prepare ({ .sampleRate = sampleRate, .maxBlockSize = quantum });
}

void Reverb::reset()
{
    device.reset();
    isRunning = false;
}

void Reverb::set (rev::Parameter p, float value)
{
    if (std::exchange (sent[p], value) != value)
        device.setParameter (p, value);
}

void Reverb::process (const StereoBlock& input, StereoBlock& output, const FxInput& in)
{
    if (! std::exchange (isRunning, true))
        tail.restart();

    set (rev::decay, in.setting (decay));
    set (rev::lowCut, in.setting (lowCut));
    set (rev::highCut, in.setting (highCut));

    StereoBlock wet = input;
    dsp::Block audio;
    audio.left = wet.channels[0].data();
    audio.right = wet.channels[1].data();
    audio.numSamples = quantum;
    device.process (audio);
    add (output, wet);

    // What is left in it when it stops is inaudible, so it needn't be cleared.
    tail.saw (std::max (peakOf (input), peakOf (wet)));
    isRunning = ! tail.isOver (0.25 * sampleRate);
}
}
