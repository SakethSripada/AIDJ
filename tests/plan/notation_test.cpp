#include "plan/Notation.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <random>

namespace spritz::plan::test
{
using Catch::Approx;
using Shape = Curve::Shape;

namespace
{
Lane read (std::string_view name, std::string_view text)
{
    const auto lane = parseLane (name, text);
    INFO (name << " = " << text << ": " << (lane ? "" : lane.error().message));
    REQUIRE (lane);
    return *lane;
}

std::string problem (std::string_view name, std::string_view text)
{
    const auto lane = parseLane (name, text);
    REQUIRE (! lane);
    return lane.error().message;
}

bool mentions (const std::string& text, std::string_view part)     { return text.find (part) != std::string::npos; }
}

TEST_CASE ("bars count from 1 and beats after the point", "[plan][notation]")
{
    CHECK (*parseBar ("1") == 0);
    CHECK (*parseBar ("17") == 16);
    CHECK (*parseBar ("17.3") == 16.5);
    CHECK (*parseBar ("17.1.5") == 16.125);
    CHECK (printBar (16.5) == "17.3");
    CHECK (printBar (-1) == "0");
    CHECK (*parseBar (printBar (-2.25)) == -2.25);

    for (const auto* wrong : { "", "x", "17.", "17.5", "17.0", "17.3x", "1e9", "17.-1", "--3", "9999999999999999999999" })
    {
        INFO (wrong);
        CHECK (! parseBar (wrong));
    }
}

TEST_CASE ("lanes read as they are written in the handbook", "[plan][notation]")
{
    const auto low = read ("low", "0 17:off");
    CHECK (low.curve.first == 1);
    REQUIRE (low.curve.steps.size() == 1);
    CHECK (low.curve.steps[0] == Curve::Step { 16, 16, 0, Shape::jump });

    const auto vol = read ("vol", "off 1-9:0~s");
    CHECK (vol.curve.first == 0);
    CHECK (vol.curve.steps[0] == Curve::Step { 0, 8, 1, Shape::smooth });

    const auto echo = read ("echo", "0% 29-33:60%");
    CHECK (echo.curve.steps[0].value == Approx (0.6));

    CHECK (read ("bass", "-6dB, 9:+1.5 ").curve.steps[0].value == Approx (std::pow (10, 1.5 / 20)));
    CHECK (read ("echo.time", "1/2").curve.first == 0.5f);
    CHECK (read ("echo.stems", "drums+vocals").curve.first == 9);
    CHECK (read ("platter", "100% 4-5:0%~exp").curve.steps[0].shape == Shape::exponential);
    CHECK (read ("reverb.lowcut", "0.5kHz").param == "reverb.lowCut");
}

TEST_CASE ("names that people use lead to one lane", "[plan][notation]")
{
    CHECK (read ("other", "off").param == "melody");
    CHECK (read ("Volume", "off").param == "vol");
    CHECK (printedName (*findParam ("fader")) == "vol");

    CHECK (read ("filter", "20Hz 17-33:400Hz~exp").param == "highpass");
    CHECK (read ("filter", "20kHz 17-33:400Hz").param == "lowpass");
    CHECK (read ("filter", "300Hz 1-9:20kHz").param == "lowpass");
}

TEST_CASE ("every lane prints as it is read", "[plan][notation]")
{
    for (const auto& [name, text] : std::initializer_list<std::pair<const char*, const char*>> {
             { "low", "0 17:off" }, { "vol", "off 1-9:0~s" }, { "mid", "-4.5 5-9:-9 9-17:off~exp" }, { "highpass", "off 17-33:400Hz" },
             { "lowpass", "300Hz 9:off" }, { "echo", "0% 29-33:60%" }, { "key", "0st 9:-1st" }, { "echo.time", "0.75 3.2:0.5" },
             { "reverb.decay", "2.5s 2:8s" }, { "loop", "off 5:16 9:off" }, { "platter", "100% 2:-350%" }, { "cue", "off 2:on" },
             { "roll.stems", "all 3:drums+vocals" }, { "gate.pattern", "3" } })
    {
        const auto lane = read (name, text);
        CHECK (print (lane) == std::string (name) + " = " + text);
    }
}

TEST_CASE ("whatever is printed reads as the same curve", "[plan][notation]")
{
    std::mt19937 random (7);
    const auto pick = [&] (double from, double to) { return std::uniform_real_distribution<double> (from, to) (random); };

    for (const auto& info : engine::deckParameters())
        for (int round = 0; round < 40; ++round)
        {
            const bool jumpsOnly = info.unit == engine::ParamInfo::Unit::mask || info.unit == engine::ParamInfo::Unit::toggle;
            const auto value = [&] { const double v = pick (info.min, info.max); return (float) (jumpsOnly ? std::round (v) : v); };

            Curve curve { value(), {} };
            for (double bar = 0; curve.steps.size() < 6;)
            {
                const double start = bar + (double) (int) pick (0, 12) / 4, end = jumpsOnly || round % 3 == 0 ? start : start + (double) (int) pick (1, 30) / 4;
                curve.steps.push_back ({ start, end, value(), end == start ? Shape::jump : (Shape) (int) pick (1, 3.999) });
                bar = end;
            }

            const auto text = print (curve, info);
            const auto again = parseCurve (text, info);
            INFO (info.id << " = " << text << (again ? "" : " " + again.error().message));
            REQUIRE (again);
            CHECK (print (*again, info) == text);
            REQUIRE (again->steps.size() == curve.steps.size());

            for (std::size_t i = 0; i < curve.steps.size(); ++i)
            {
                CHECK (again->steps[i].startBar == curve.steps[i].startBar);
                CHECK (again->steps[i].endBar == curve.steps[i].endBar);
                CHECK (again->steps[i].shape == curve.steps[i].shape);
                CHECK (again->steps[i].value == Approx (curve.steps[i].value).epsilon (1.0e-4).margin (1.0e-4));
            }
        }
}

TEST_CASE ("errors name the word and what would be right", "[plan][notation]")
{
    CHECK (mentions (problem ("voc", "0"), "vocals"));
    CHECK (mentions (problem ("lwo", "0"), "did you mean low"));
    CHECK (mentions (problem ("low", ""), "first value"));
    CHECK (mentions (problem ("low", "17:off"), "before '17:off'"));
    CHECK (mentions (problem ("low", "0 17:loud"), "bar 17"));
    CHECK (mentions (problem ("low", "0 17:loud"), "'loud'"));
    CHECK (mentions (problem ("low", "0 off"), "says no bar"));
    CHECK (mentions (problem ("low", "0 9-17:-6 13:off"), "before bar 17"));
    CHECK (mentions (problem ("low", "0 17-9:off"), "ends before"));
    CHECK (mentions (problem ("low", "0 0:off"), "from 1"));
    CHECK (mentions (problem ("low", "0 9:off~s"), "can't bend"));
    CHECK (mentions (problem ("low", "0 9-17:off~wavy"), "~wavy"));
    CHECK (mentions (problem ("low", "0 9: off"), "without a space"));
    CHECK (mentions (problem ("vol", "+12"), "from off to 0"));
    CHECK (mentions (problem ("echo", "0.6"), "%"));
    CHECK (mentions (problem ("loop", "0 5-9:4"), "only jump"));
}

TEST_CASE ("no input breaks the reader", "[plan][notation]")
{
    std::mt19937 random (11);
    const std::string letters = "0123456789.:-~+% \toffexpsHzkdBvocal,/\n\x01\xff";
    const char* names[] = { "low", "filter", "echo", "echo.time", "loop", "platter", "tempo", "roll.stems", "cue", "gate.pattern", "key" };
    int readable = 0;

    for (int i = 0; i < 60000; ++i)
    {
        std::string text = i % 2 == 0 ? "0 9-17:-6~s 17:off" : "";
        const auto edits = 1 + random() % 4;
        for (unsigned e = 0; e < edits; ++e) text.insert (text.begin() + (std::ptrdiff_t) (random() % (text.size() + 1)), letters[random() % letters.size()]);
        if (random() % 3 == 0) text.erase (random() % text.size(), 1 + random() % 4);

        const auto lane = parseLane (names[random() % std::size (names)], text);
        if (! lane) { REQUIRE (! lane.error().message.empty()); continue; }
        ++readable;

        // What was accepted is a sound curve, and its print is accepted as well.
        const auto& info = *findLaneInfo (lane->param);
        double before = 0;
        for (const auto& s : lane->curve.steps)
        {
            REQUIRE (s.startBar >= before - 1.0e-6);
            REQUIRE (s.endBar >= s.startBar);
            REQUIRE (s.value >= info.min);
            REQUIRE (s.value <= info.max);
            before = s.endBar;
        }

        const auto printed = print (lane->curve, info);
        INFO (text << " -> " << printed);
        const auto again = parseCurve (printed, info);
        REQUIRE (again);
        REQUIRE (print (*again, info) == printed);
    }

    CHECK (readable > 1000);
}

TEST_CASE ("glides move in what is heard", "[plan][curve]")
{
    using Unit = engine::ParamInfo::Unit;
    const auto level = read ("vol", "0 1-5:-12").curve;
    CHECK (20 * std::log10 (level.valueAt (2)) == Approx (-6).margin (0.01));
    CHECK (level.valueAt (99) == Approx (std::pow (10, -0.6)));

    // Two glides through silence at the same time keep the power even.
    const auto up = read ("vol", "off 1-5:0").curve, down = read ("vol", "0 1-5:off").curve;
    for (const double bar : { 0.5, 1.0, 2.0, 3.7 })
        CHECK (std::pow (up.valueAt (bar), 2) + std::pow (down.valueAt (bar), 2) == Approx (1));

    CHECK (read ("highpass", "100Hz 1-3:400Hz").curve.valueAt (1, Unit::hertz) == Approx (200));
    CHECK (read ("echo", "0% 1-5:60%").curve.valueAt (2, Unit::percent) == Approx (0.3));
    CHECK (read ("low", "0 5:off").curve.valueAt (3.999) == 1);
    CHECK (read ("low", "0 5:off").curve.valueAt (4) == 0);
}
}
