#pragma once

#include "critic/Critic.h"

namespace spritz::control
{
/** One mix as a picture for a model that can see: how loud each stem of both tracks is in every bar, the lanes
    that make it so, how energetic the result is, and what the critic found, all over the same bars.

    It has no titles in it. A model may take orders from words in a picture as it may from text, and here
    they can't be put in quotes. */
std::string mixPicture (const plan::SetPlan&, const critic::Audition&, const TrackSource&);
}
