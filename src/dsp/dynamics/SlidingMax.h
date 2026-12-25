#pragma once

#include <algorithm>
#include <bit>
#include <cstdint>
#include <vector>

namespace spritz::dsp
{
/** The largest of the last `window` values, in constant average time. The window may change
    at any sample. Growing it can't bring back values that have already left. */
template <typename Value>
class SlidingMax
{
public:
    void prepare (int maxWindow)
    {
        entries.assign (std::bit_ceil ((std::size_t) maxWindow + 1), {});
        mask = (std::uint32_t) entries.size() - 1;
        reset();
    }

    void reset()    { first = last = now = 0; }

    Value push (Value x, int window)
    {
        // The queue holds only values that are larger than everything after them.
        while (first != last && entries[(last - 1) & mask].value <= x)
            --last;

        entries[last++ & mask] = { x, now };

        while (now - entries[first & mask].time >= (std::uint32_t) window)
            ++first;

        ++now;
        return entries[first & mask].value;
    }

private:
    struct Entry
    {
        Value value = 0;
        std::uint32_t time = 0;
    };

    std::vector<Entry> entries;
    std::uint32_t mask = 0, first = 0, last = 0, now = 0;   // these wrap around, which is harmless
};
}
