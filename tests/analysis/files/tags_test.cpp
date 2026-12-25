#include "Sounds.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::analysis;

TEST_CASE ("Tags are read, and the front cover before others", "[tags]")
{
    const auto tags = readTags (dataFile ("lame_vbr.mp3"));
    REQUIRE (tags);
    CHECK (tags->title == "Sch\xc3\xb6n");
    CHECK (tags->artist == "Someone");
    CHECK (tags->genre == "House");
    CHECK (tags->comment == "first drop");
    CHECK (tags->label == "A Label");
    CHECK (tags->key == "8A");
    CHECK (tags->year == 1999);
    CHECK (tags->bpm == 124);
    CHECK (tags->seconds == Catch::Approx (0.68).margin (0.06));
    CHECK (std::string (tags->picture.begin(), tags->picture.end()) == "\x89PNG front");
}

TEST_CASE ("A file without tags has none, and one that is no sound file is an error", "[tags]")
{
    const TemporaryFolder folder;
    const auto tags = readTags (dataFile ("no_header.mp3"));
    REQUIRE (tags);
    CHECK (tags->title.empty());
    CHECK (tags->bpm == 0);
    CHECK (tags->picture.empty());
    CHECK_FALSE (readTags (folder.file ("missing.mp3")));
    CHECK_FALSE (readTags (folder.write ("notes.txt", Bytes().text ("nothing to hear").data)));
}
