#include "engine/deck/Stretcher.h"

namespace spritz::engine
{
StretcherPool::StretcherPool (int count, double sampleRate)
{
    for (int i = 0; i < count * 2; ++i)
        all.push_back (std::make_unique<Stretcher> (i % 2 == 0 ? 2 : maxChannels, sampleRate));

    for (const auto& s : all) available.push_back (s.get());
}

Stretcher* StretcherPool::borrow (int channels) noexcept
{
    for (std::size_t i = available.size(); i-- > 0;)
    {
        if (available[i]->channels() != channels) continue;
        auto* const lent = available[i];
        available.erase (available.begin() + (std::ptrdiff_t) i);
        return lent;
    }

    return nullptr;
}

void StretcherPool::giveBack (Stretcher* s) noexcept
{
    // There is room: only what was borrowed comes back.
    if (s != nullptr) available.push_back (s);
}
}
