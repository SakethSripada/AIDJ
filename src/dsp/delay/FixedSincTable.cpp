#include "FixedSincTable.h"
#include "SincTable.h"

namespace spritz::dsp
{
namespace
{
constexpr double cutoffsPerOctave = 4.0;
}

template <int numTaps>
FixedSincTable<numTaps>::FixedSincTable (int numCutoffs, double beta)
{
    for (int c = 0; c < numCutoffs; ++c)
        banks.push_back (makeSincRows ({ numTaps, numPhases, std::exp2 (-c / cutoffsPerOctave), numTaps / 2.0, beta }));
}

template <int numTaps>
int FixedSincTable<numTaps>::cutoffFor (double speed) const
{
    // A few percent over normal speed only folds what is already above 20 kHz.
    const double magnitude = std::abs (speed);
    return magnitude < 1.03 ? 0 : std::min ((int) banks.size() - 1, (int) std::ceil (std::log2 (magnitude) * cutoffsPerOctave));
}

template <> const FixedSincTable<32>& FixedSincTable<32>::shared()  { static const FixedSincTable table (9, 9.0); return table; }
template <> const FixedSincTable<16>& FixedSincTable<16>::shared()  { static const FixedSincTable table (9, 7.0); return table; }
template <> const FixedSincTable<8>& FixedSincTable<8>::shared()    { static const FixedSincTable table (1, 5.0); return table; }

template class FixedSincTable<32>;
template class FixedSincTable<16>;
template class FixedSincTable<8>;
}
