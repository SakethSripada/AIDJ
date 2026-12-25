#include "critic/suggest/Rules.h"
#include <algorithm>
#include <cmath>

namespace spritz::critic
{
namespace
{
/** Styles in which the new track isn't heard before the switch, so it doesn't matter what it has there. */
bool startsAtSwitch (const plan::Style& s)      { return s.tempo == plan::TempoMove::atSwitch && s.name != "drop swap"; }

struct Length { double bars, change; };

std::vector<Length> lengthsFor (const plan::Style& style, double bpm)
{
    // Above 150 BPM a phrase passes so fast that a mix takes two.
    const double usual = style.usualBars * (bpm > 150 && style.usualBars >= 8 ? 2 : 1);
    std::vector<Length> result { { usual, usual * style.switchAt } };
    if (usual >= 16 && usual / 2 >= style.shortestBars) result.push_back ({ usual / 2, usual / 2 * style.switchAt });
    return result;
}

/** Where a new track may take over: anywhere that something begins and enough is left. */
std::vector<double> entries (const Shape& to)
{
    std::vector<double> result;
    const double latest = std::max (to.bars() * 0.6, 1.0);

    for (const int bar : to.phrases())
    {
        if (bar > latest) break;
        const auto kind = to.sectionAt (bar).kind;
        if (kind == Section::Kind::outro) continue;
        result.push_back (bar);
    }
    if (result.empty()) result.push_back (0);
    return result;
}
}

std::vector<Candidate> candidatesFor (const Pairing& pair, std::string_view wanted, double earliest, double latest)
{
    std::vector<Candidate> result;
    const auto ins = entries (pair.to);
    const double end = pair.from.bars();
    if (latest <= 0) latest = end;

    for (const auto& style : plan::styles())
    {
        if (! wanted.empty() && style.name != wanted) continue;

        for (const auto& length : lengthsFor (style, pair.bpm()))
            for (const int leave : pair.from.phrases())
            {
                Candidate c { &style, (double) leave, 0, length.bars, length.change, 0, {} };
                if (const double at = c.atBar (pair); at < earliest - 0.01 || at > latest + 0.01 || at >= end - 0.25 || at < pair.entered) continue;

                for (const double enter : ins)
                {
                    c.enter = enter;
                    if (c.inBar (pair) < -0.01 && ! startsAtSwitch (style)) continue;
                    result.push_back (c);
                }
            }
    }

    return result;
}
}
