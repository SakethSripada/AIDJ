#include "engine/mixer/StemEffects.h"

namespace spritz::engine::mix
{
void StemSet::collect (StemMask mask, StereoBlock& sum) const
{
    bool isFirst = true;

    for (std::size_t s = 0; s < contents.size(); ++s)
        if ((contents[s] & mask) != 0)
        {
            if (isFirst) sum = blocks[s];
            else add (sum, blocks[s]);
            isFirst = false;
        }

    if (isFirst) clear (sum);
}

void StemSet::replace (StemMask mask, const StereoBlock& changed)
{
    std::size_t home = contents.size();

    for (std::size_t s = 0; s < contents.size(); ++s)
        if ((contents[s] & mask) != 0)
        {
            if (home == contents.size())
            {
                home = s;
                blocks[s] = changed;
            }
            else
            {
                contents[home] |= contents[s];
                contents[s] = 0;
            }
        }
}

void InsertSlot::prepare (std::unique_ptr<Insert> e, double sampleRate)
{
    effect = std::move (e);
    presence.prepare (sampleRate, 0.006);
    reset();
}

void InsertSlot::reset()
{
    effect->reset();
    presence.snap (0);
    isRunning = false;
}

void InsertSlot::begin (const FxInput& in, StemMask wantedStems)
{
    const bool wanted = ! isSilent (in.amount) && wantedStems != 0;

    if (presence.now() == 0)
    {
        if (wanted && (! isRunning || stems != wantedStems))
            effect->reset();

        isRunning = wanted;
        stems = wantedStems;
    }

    share = presence.toward (wanted && stems == wantedStems ? 1.0f : 0.0f);
}

void InsertSlot::process (StemSet& set, const FxInput& in)
{
    StereoBlock dry, wet;
    set.collect (stems, dry);
    wet = dry;
    effect->process (wet, in);

    if (! isUnity (share))
        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t n = 0; n < (std::size_t) quantum; ++n)
                wet.channels[c][n] = dry.channels[c][n] + at (share, (int) n) * (wet.channels[c][n] - dry.channels[c][n]);

    set.replace (stems, wet);
}

void InsertSlot::listen (const StemSet& set, StemMask wanted, const MixerTime& time)
{
    StereoBlock sum;
    set.collect (wanted, sum);
    effect->listen (sum, time);
}
}
