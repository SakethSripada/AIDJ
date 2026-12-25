#include "FakeHost.h"
#include "control/picture/Canvas.h"
#include "control/picture/MixPicture.h"
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <fstream>

using namespace spritz;
using namespace spritz::control;

TEST_CASE ("a canvas draws what it is told and nothing outside")
{
    Canvas c (40, 20, { 255, 255, 255 });
    c.fill (-5, -5, 10, 10, { 255, 0, 0 });
    c.fill (35, 15, 100, 100, { 0, 0, 255 });
    c.text (30, 10, "\xff long", { 0, 0, 0 });
    c.line (-100, -100, 200, 200, { 0, 255, 0 });
    CHECK (c.at (1, 4).r == 255);
    CHECK (c.at (39, 19).b == 255);
    CHECK (c.at (20, 2).g == 255);
    CHECK (c.png().substr (0, 8) == "\x89PNG\r\n\x1a\n");
}

TEST_CASE ("the picture of a mix")
{
    test::FakeHost host;
    host.editAsPerson ("x7.at = 41\nx7.in = 25\nx7.out.echo = 0% 13-17:40%\nx7.in.filter = 400Hz 1-9:20Hz\ni7.unloop(81)");
    auto heard = host.audition (7, "", [] (double) { return true; });
    REQUIRE (heard);
    const auto png = mixPicture (*host.state()->plan, *heard, host.tracks());
    CHECK (png.substr (1, 3) == "PNG");
    CHECK (png.size() < 200000);

    // To look at it: SPRITZ_PICTURE=/tmp/mix.png
    if (const auto* file = std::getenv ("SPRITZ_PICTURE")) std::ofstream (file, std::ios::binary) << png;

    heard->report.mix = 99;
    CHECK (mixPicture (*host.state()->plan, *heard, host.tracks()).empty());
}
