#include "plan/Song.h"
#include <catch2/catch_test_macros.hpp>

namespace spritz::plan
{
TEST_CASE ("versions of a song are the same song", "[plan]")
{
    const auto song = [] (const char* artist, const char* title)
    {
        Track t;
        t.artist = artist;
        t.title = title;
        return songOf (t);
    };

    const auto plain = song ("Someone", "Chasing Marks");
    for (const auto* title : { "Chasing Marks (Instrumental)", "chasing marks - extended mix", "Chasing Marks [Club Mix]" }) CHECK (song ("someone", title) == plain);
    CHECK (song ("Someone else", "Chasing Marks") != plain);
    CHECK (song ("Someone", "Marks") != plain);
    CHECK (song ("Someone", "Instrumental") != plain);
    CHECK (song ("Someone", "").empty());
}
}
