#include "Allocations.h"
#include "EngineTests.h"
#include <catch2/catch_test_macros.hpp>

using namespace aidj;
using namespace aidj::engine;
using namespace aidj::engine::test;

TEST_CASE ("At its own tempo a record comes out bit for bit", "[engine]")
{
    const auto music = musicAt (120, 400000);
    Stage stage;
    stage.player.publish (planOf ({ { .asset = music, .startBeat = 1, .endBeat = 16 } }));
    stage.run (300032);

    std::vector<float> l (300032), r (300032);
    music->read (0, -22050, l, r);

    const auto& heard = stage.left (0);
    CHECK (std::all_of (heard.begin(), heard.begin() + 22050 - 88, [] (float x) { return x == 0; }));
    int different = 0;
    for (std::size_t i = 22050; i < heard.size(); ++i) different += heard[i] != l[i] ? 1 : 0;
    CHECK (different == 0);
}
