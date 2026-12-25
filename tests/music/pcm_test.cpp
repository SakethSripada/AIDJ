#include "Allocations.h"
#include "media/RamPcm.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace spritz;

namespace
{
std::vector<float> sine (std::size_t frames, float level)
{
    std::vector<float> x (frames);
    for (std::size_t i = 0; i < frames; ++i)
        x[i] = level * (float) std::sin (0.0713 * (double) i);
    return x;
}
}

TEST_CASE ("Sound of 16 bits comes back unchanged", "[media]")
{
    std::vector<float> left (1000), right (1000);
    for (int i = 0; i < 1000; ++i)
    {
        left[(std::size_t) i] = (float) (i * 65 - 32768) / 32768.0f;
        right[(std::size_t) i] = (float) (-i * 7) / 32768.0f;
    }

    const auto pcm = RamPcm::make ({ left, right });
    REQUIRE (pcm);

    std::vector<float> l (1000), r (1000);
    CHECK ((*pcm)->read (0, 0, l, r));
    CHECK ((l == left));
    CHECK ((r == right));
}

TEST_CASE ("Finer sound keeps a noise floor of 16 bits, and loud stems don't clip", "[media]")
{
    const auto loud = sine (20000, 1.7f);
    const std::vector<float> silence (20000);
    const std::array<RamPcm::Stereo, 4> stems { { { loud, silence }, { silence, loud }, { loud, loud }, { silence, silence } } };
    const auto pcm = RamPcm::make (stems);
    REQUIRE (pcm);
    REQUIRE ((*pcm)->stems() == 4);

    std::vector<float> l (20000), r (20000);
    (*pcm)->read (2, 0, l, r);

    double error = 0;
    for (std::size_t i = 0; i < l.size(); ++i)
        error += std::pow ((double) (l[i] - loud[i]), 2);
    CHECK (10 * std::log10 (error / 20000) < -90);

    (*pcm)->read (3, 0, l, r);
    CHECK ((l == silence));
}

TEST_CASE ("Reads outside the recording are silent and never touch memory", "[media]")
{
    const std::vector<float> ones (100, 0.5f);
    const auto pcm = RamPcm::make ({ ones, ones });
    REQUIRE (pcm);

    std::vector<float> l (400), r (400);

    for (const Frame start : { -100000, -399, -200, -100, -1, 0, 50, 99, 100, 163, 164, 100000 })
    {
        std::fill (l.begin(), l.end(), 9.0f);
        CHECK (test::allocationsIn ([&] { (*pcm)->read (0, start, l, r); }) == 0);

        for (Frame i = 0; i < 400; ++i)
            REQUIRE (l[(std::size_t) i] == (start + i >= 0 && start + i < 100 ? 0.5f : 0.0f));
    }

    (*pcm)->read (1, 0, l, r);
    CHECK (l[10] == 0);
}

TEST_CASE ("Stored samples make the same sound again", "[media]")
{
    const auto x = sine (5000, 0.6f), y = sine (5000, 0.2f);
    const auto first = RamPcm::make ({ x, y });
    REQUIRE (first);

    std::vector<std::int16_t> stored;
    for (int channel = 0; channel < 2; ++channel)
    {
        const auto samples = (*first)->samples (0, channel);
        stored.insert (stored.end(), samples.begin(), samples.end());
    }

    const auto second = RamPcm::fromSamples (stored, 5000, 1, (*first)->scale());
    REQUIRE (second);

    std::vector<float> a (5000), b (5000), c (5000), d (5000);
    (*first)->read (0, 0, a, b);
    (*second)->read (0, 0, c, d);
    CHECK ((a == c));
    CHECK ((b == d));

    CHECK_FALSE (RamPcm::fromSamples (stored, 4999, 1, 1));
    CHECK_FALSE (RamPcm::make ({ x, std::span (y).first (100) }));
}
