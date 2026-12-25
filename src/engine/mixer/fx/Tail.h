#pragma once

#include "engine/mixer/Blocks.h"

namespace spritz::engine::mix
{
/** Tells when an effect with a tail can rest: nothing goes in, and nothing has come out for as long as
    something might still be on its way. */
class TailWatch
{
public:
    void saw (float loudest)                    { quietFrames = loudest > inaudible ? 0 : quietFrames + quantum; }
    bool isOver (double longestGapFrames) const { return (double) quietFrames > longestGapFrames; }
    void restart()                              { quietFrames = 0; }

private:
    Frame quietFrames = 0;
};
}
