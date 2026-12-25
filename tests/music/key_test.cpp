#include "music/Key.h"
#include "music/TrackAnalysis.h"
#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace spritz;

namespace
{
Key key (std::string_view text)
{
    const auto k = Key::parse (text);
    REQUIRE (k);
    return *k;
}
}

TEST_CASE ("Keys sit where DJs expect them on the wheel", "[music]")
{
    CHECK (key ("Am").camelot() == "8A");
    CHECK (key ("C").camelot() == "8B");
    CHECK (key ("G").camelot() == "9B");
    CHECK (key ("F#m").camelot() == "11A");
    CHECK (key ("Ebm").camelot() == "2A");
    CHECK (key ("E").camelot() == "12B");
    CHECK (key ("B").camelot() == "1B");

    std::set<std::string> all;
    for (int tonic = 0; tonic < 12; ++tonic)
        for (const bool isMinor : { false, true })
        {
            const Key k { tonic, isMinor };
            all.insert (k.camelot());
            CHECK (Key::parse (k.camelot()) == k);
            CHECK (Key::parse (k.name()) == k);
            CHECK (k.relative().relative() == k);
            CHECK (k.relative().wheelNumber() == k.wheelNumber());
        }
    CHECK (all.size() == 24);
}

TEST_CASE ("Keys are read the way files and programs write them", "[music]")
{
    for (const auto text : { "Am", "A minor", "a min", "A-Minor", "8A", "8a", "08A", "1m", "A moll" })
        CHECK (Key::parse (text) == Key { 9, true });

    for (const auto text : { "Gb", "Gbmaj", "F#", "F# major", "G\xe2\x99\xad", "2B", "7d", "GbM" })
        CHECK (Key::parse (text) == Key { 6, false });

    for (const auto text : { "", "H", "13A", "0A", "8C", "Amaj7", "All", "8", "A#x" })
        CHECK_FALSE (Key::parse (text));
}

TEST_CASE ("Relations say what can be layered", "[music]")
{
    CHECK (relationBetween (key ("8A"), key ("8A")) == KeyRelation::same);
    CHECK (relationBetween (key ("8A"), key ("8B")) == KeyRelation::relative);
    CHECK (relationBetween (key ("8A"), key ("9A")) == KeyRelation::fifth);
    CHECK (relationBetween (key ("8A"), key ("7A")) == KeyRelation::fifth);
    CHECK (relationBetween (key ("8A"), key ("10A")) == KeyRelation::wholeTone);
    CHECK (relationBetween (key ("8A"), key ("3A")) == KeyRelation::semitone);
    CHECK (relationBetween (key ("8A"), key ("9B")) == KeyRelation::far);
    CHECK (isCompatible (key ("12A"), key ("1A")));
}

TEST_CASE ("The smallest shift wins, and the same key among equals", "[music]")
{
    CHECK (shiftToMatch (key ("9A"), key ("8A")) == 0);
    CHECK (shiftToMatch (key ("Bbm"), key ("Am")) == -1);
    CHECK (shiftToMatch (key ("G#m"), key ("Am")) == 1);
    CHECK_FALSE (shiftToMatch (key ("Ebm"), key ("Am"), 0));

    for (int tonic = 0; tonic < 12; ++tonic)
    {
        const Key moving { tonic, true }, fixed { 9, true };
        if (const auto shift = shiftToMatch (moving, fixed))
            CHECK (isCompatible (moving.transposed (*shift), fixed));
    }
}

TEST_CASE ("Section names go both ways", "[music]")
{
    for (const auto name : { "intro", "verse", "build", "drop", "breakdown", "outro" })
        CHECK (nameOf (*sectionKind (name)) == name);
    CHECK_FALSE (sectionKind ("chorus"));
}
