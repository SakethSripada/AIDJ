#include "DeviceTests.h"
#include "dsp/devices/utility/UtilityDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz::dsp;
using Catch::Approx;

namespace
{
std::unique_ptr<Processor> make()   { return std::make_unique<UtilityDevice>(); }

/** The steady output for a constant input. */
std::pair<float, float> level (std::initializer_list<std::pair<const char*, float>> settings, float left, float right)
{
    auto device = test::prepared (make);
    for (auto& [id, value] : settings) test::set (*device, id, value);
    device->reset();
    test::Stereo audio (48000);
    std::fill (audio.left.begin(), audio.left.end(), left);
    std::fill (audio.right.begin(), audio.right.end(), right);
    test::run (*device, audio, 512);
    return { audio.left.back(), audio.right.back() };
}

void check (std::pair<float, float> actual, float left, float right)
{
    CHECK (actual.first == Approx (left).margin (1.0e-5));
    CHECK (actual.second == Approx (right).margin (1.0e-5));
}
}

TEST_CASE ("utility meets the device contract", "[utility]")
{
    test::checkCommon (make);
    test::checkNoClicks (make);
}

TEST_CASE ("utility is exact at its defaults", "[utility]")
{
    auto device = test::prepared (make);
    auto audio = test::noise (0.5f, 4800);
    const auto original = audio;
    test::run (*device, audio, 256);
    CHECK (audio.left == original.left);
    CHECK (audio.right == original.right);
}

TEST_CASE ("utility routes and scales channels", "[utility]")
{
    check (level ({ { "gain", -70 } }, 0.5f, 0.2f), 0, 0);
    check (level ({ { "gain", 6.0206f } }, 0.2f, 0.1f), 0.4f, 0.2f);
    check (level ({ { "balance", 100 } }, 0.5f, 0.2f), 0, 0.2f);
    check (level ({ { "width", 0 } }, 0.5f, 0.1f), 0.3f, 0.3f);
    check (level ({ { "width", 200 } }, 0.5f, 0.1f), 0.7f, -0.1f);
    check (level ({ { "channels", 1 } }, 0.5f, 0.1f), 0.5f, 0.5f);
    check (level ({ { "channels", 2 } }, 0.5f, 0.1f), 0.1f, 0.1f);
    check (level ({ { "channels", 3 } }, 0.5f, 0.1f), 0.1f, 0.5f);
    check (level ({ { "channels", 4 } }, 0.5f, 0.1f), 0.3f, 0.3f);
    check (level ({ { "invertRight", 1 } }, 0.5f, 0.1f), 0.5f, -0.1f);
    check (level ({ { "bassMono", 1 } }, 0.5f, 0.1f), 0.3f, 0.3f);
}

TEST_CASE ("bass mono leaves high frequencies in stereo", "[utility]")
{
    auto device = test::prepared (make);
    test::set (*device, "bassMono", 1);
    device->reset();
    auto audio = test::sine (5000, 0.5f, 48000, 48000);
    std::fill (audio.right.begin(), audio.right.end(), 0.0f);
    test::run (*device, audio, 512);
    CHECK (test::levelAt (audio.left, 5000, 48000) - test::levelAt (audio.right, 5000, 48000) > 25.0);
}
