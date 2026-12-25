#include "Measure.h"
#include <catch2/catch_test_macros.hpp>
#include <ctime>

using namespace spritz;
using namespace spritz::engine;
using namespace spritz::engine::test;

/** Not run by itself, as it says more about the machine than about the mixer: spritz_mixer_tests "[cost]" */
TEST_CASE ("What a deck costs", "[.][cost]")
{
    // Percent of one core, the least of several tries, since other programs only ever add.
    const auto cost = [] (const std::function<void (MixerRig&)>& prepare)
    {
        double least = 100;

        for (int attempt = 0; attempt < 25; ++attempt)
        {
            MixerRig rig (44100, 1);
            rig.isKeeping = false;
            rig.play (0, noise (0.02f), true);
            prepare (rig);
            rig.advance (22050);
            const int quanta = 1000;
            const auto start = std::clock();
            for (int i = 0; i < quanta; ++i) rig.render();
            least = std::min (least, 100.0 * (double) (std::clock() - start) / CLOCKS_PER_SEC / (quanta * quantum / 44100.0));
        }

        return least;
    };

    const double plain = cost ([] (MixerRig&) {});
    std::string report = "one deck without effects, with all buses: " + std::to_string (plain) + " %\n";

    for (int f = 0; f < numFx; ++f)
        report += std::string (nameOf ((Fx) f)) + ": " + std::to_string (cost ([f] (MixerRig& r) { r.snap (fxAmount (0, (Fx) f), 1); }) - plain) + " %\n";

    report += "both filters: " + std::to_string (cost ([] (MixerRig& r)
    {
        r.snap (deckParam (0, DeckParam::highPass), 100);
        r.snap (deckParam (0, DeckParam::lowPass), 5000);
    }) - plain) + " %\n";

    const auto everything = [] (MixerRig& r)
    {
        for (int f = 0; f < numFx; ++f) r.snap (fxAmount (0, (Fx) f), 0.7f);
        r.snap (fxStems (0, Fx::echo), 8);
        r.snap (fxStems (0, Fx::reverb), 8);
        r.snap (deckParam (0, DeckParam::highPass), 100);
        r.snap (deckParam (0, DeckParam::lowPass), 5000);
    };

    report += "everything: " + std::to_string (cost (everything)) + " %\n";
    report += "an empty deck and the buses: " + std::to_string (cost ([] (MixerRig& r) { r.stop (0); r.advance (5 * 44100); })) + " %";
    WARN (report);
}
