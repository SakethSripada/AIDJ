#include "Fakes.h"
#include <algorithm>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace spritz;
using namespace spritz::midi;
using namespace spritz::midi::test;
using Catch::Matchers::WithinAbs;

namespace
{
const std::string small = R"({ "name": "x", "modes": ["cues", "loops"], "controls": [
    { "midi": "90 3F", "do": "shift" },
    { "midi": "90 0B", "shiftMidi": "90 47", "do": "play", "shift": "reverse", "deck": "left", "lamp": true },
    { "midi": "90 0C", "do": "cue", "shift": "toStart", "deck": "left", "lamp": true },
    { "midi": "90 72", "do": "otherDeck", "deck": "left", "lamp": true },
    { "midi": "90 10", "do": "mode cues", "deck": "left", "lamp": true },
    { "midi": "90 11", "do": "mode loops", "deck": "left", "lamp": true },
    { "midi": "97 00..07", "do": "hotCue 1..8", "shift": "clearHotCue 1..8", "deck": "left", "mode": "cues", "lamp": true },
    { "midi": "97 00..07", "do": ["loop 1/4", "loop 1/2", "loop 1", "loop 2", "loop 4", "loop 8", "loop 16", "loop 32"], "deck": "left", "mode": "loops", "lamp": true },
    { "midi": "B0 13", "low": "B0 33", "do": "fader", "shift": "trim", "deck": "left" },
    { "midi": "B0 07", "do": "low", "deck": "left" },
    { "midi": "B6 1F", "do": "crossfader" },
    { "midi": "B6 17", "do": "filter", "deck": "left" },
    { "midi": "B6 40", "do": "browse", "shift": "browseLists" },
    { "midi": "B0 0E", "do": "loopDouble", "as": "twosComplement", "deck": "left" },
    { "midi": "94 47", "do": "effectOn", "lamp": true },
    { "midi": "94 63", "do": "nextEffect" },
    { "midi": "94 4B", "do": "effectLonger" },
    { "midi": "94 10", "do": "effectWhile 1" },
    { "midi": "94 11", "do": "effectWhile 2" },
    { "midi": "B4 02", "do": "effectAmount" },
    { "midi": "94 20", "do": "hold echo", "deck": "left", "amount": 0.7 },
    { "midi": "94 21", "do": "toggle bass", "deck": "left", "amount": 0, "lamp": true } ] })";
}

TEST_CASE ("Buttons press and release what they are for")
{
    Rig r (small);
    CHECK (r.play ("90 0B 7F") == "1 play");
    CHECK (r.play ("80 0B 40") == "1 play up");
    CHECK (r.play ("97 02 7F") == "1 hotCue 3");
    CHECK (r.play ("97 02 00") == "1 hotCue 3 up");
    CHECK (r.play ("91 0B 7F").empty());                // another channel
    CHECK (r.play ("97 02 00").empty());                // nothing was pressed
}

TEST_CASE ("SHIFT counts at the press, and a release goes to what was pressed")
{
    Rig r (small);
    r.send ("90 0B 7F");
    r.send ("90 3F 7F");
    CHECK (r.play ("90 0B 00") == "1 play up");

    CHECK (r.play ("90 0B 7F") == "1 reverse");
    r.send ("90 3F 00");
    CHECK (r.play ("90 0B 00") == "1 reverse up");

    // The device sends another number while its SHIFT is held, and may send either for the release.
    CHECK (r.play ("90 47 7F") == "1 reverse");
    CHECK (r.play ("90 0B 00") == "1 reverse up");
    CHECK (r.play ("90 0B 7F") == "1 play");
    CHECK (r.play ("90 47 00") == "1 play up");
}

TEST_CASE ("A release that got lost is made up for by the next press")
{
    Rig r (small);
    r.send ("90 0C 7F");
    CHECK (r.play ("90 0C 7F") == "1 cue up; 1 cue");
}

TEST_CASE ("Pads have modes, and leaving one while a pad is held lets go of the right thing")
{
    Rig r (small);
    r.send ("97 04 7F");
    r.send ("90 11 7F");
    CHECK (r.play ("97 04 00") == "1 hotCue 5 up");
    CHECK (r.play ("97 04 7F") == "1 loop 4");
    CHECK (r.play ("97 04 00") == "1 loop 4 up");
    r.send ("90 10 7F");
    CHECK (r.play ("97 04 7F") == "1 hotCue 5");
}

TEST_CASE ("Two decks of hardware play four")
{
    Rig r (small);
    r.send ("90 0C 7F");
    r.send ("90 72 7F");
    CHECK (r.play ("90 0C 00") == "1 cue up");          // it was pressed on deck 1
    CHECK (r.play ("90 0B 7F") == "3 play");
    r.send ("90 72 7F");
    CHECK (r.controller.deckOf (0) == 0);

    // The fader was moved for the other deck, so here the value waits for it.
    r.desk.set (engine::deckParam (0, engine::DeckParam::fader), 1);
    r.send ("B0 13 7F"); r.send ("B0 33 7F");
    r.pass (0.4);
    r.send ("90 72 7F");
    r.desk.set (engine::deckParam (2, engine::DeckParam::fader), 0);
    for (int v = 126; v > 60; --v) r.send ("B0 13 " + std::string (textOf (Address { (std::uint8_t) v, 0 })).substr (0, 2)), r.pass (0.01);
    CHECK (r.desk.value (engine::deckParam (2, engine::DeckParam::fader)) == 0);
    REQUIRE (r.controller.ghosts().size() == 1);
    CHECK (r.controller.ghosts()[0].deck == 2);
    CHECK (r.controller.ghosts()[0].hand > 0.45f);
}

TEST_CASE ("A person who touches a fader stops whoever else moves the value")
{
    Rig r (small);
    r.desk.set (engine::deckParam (0, engine::DeckParam::low), 0);
    r.send ("B0 07 40");                                // where it stands
    r.pass (0.5);
    r.desk.log.clear();
    for (const auto* v : { "42", "44", "46" }) r.send (std::string ("B0 07 ") + v), r.pass (0.01);
    CHECK (r.desk.take().starts_with ("hold low"));
    CHECK (r.desk.value (engine::deckParam (0, engine::DeckParam::low)) == 0);
}

TEST_CASE ("SHIFT makes another knob of the same one")
{
    Rig r (small);
    r.send ("B0 07 40");
    r.send ("B0 13 7F"); r.send ("B0 33 7F");
    r.pass (0.1);
    r.send ("B0 13 7E"); r.send ("B0 33 00");
    CHECK (r.desk.take().find ("1 fader=0.9") != std::string::npos);

    r.send ("90 3F 7F");
    r.pass (0.5);
    const auto trim = engine::deckParam (0, engine::DeckParam::trim);
    r.desk.set (trim, 1);
    for (const auto* v : { "7C", "7A", "78", "76" }) { r.send (std::string ("B0 13 ") + v); r.send ("B0 33 00"); r.pass (0.01); }
    CHECK (r.desk.value (trim) == 1);
}

TEST_CASE ("Knobs without ends step, and turn both ways")
{
    Rig r (small);
    CHECK (r.play ("B6 40 01") == "browse 1");
    CHECK (r.play ("B6 40 7D") == "browse -3");
    r.send ("90 3F 7F");
    CHECK (r.play ("B6 40 01") == "lists 1");
    CHECK (r.play ("B0 0E 01") == "1 loopDouble; 1 loopDouble up");
    CHECK (r.play ("B0 0E 7F") == "1 loopHalve; 1 loopHalve up");
}

TEST_CASE ("An effect section chooses, switches and sets one effect")
{
    Rig r (small);
    const auto echo = [&] (int d) { return r.desk.value (engine::fxAmount (d, engine::Fx::echo)); };
    r.send ("94 10 7F");                                // the selector stands at channel 1
    r.send ("94 11 00");
    r.send ("94 47 7F"); r.send ("94 47 00");
    CHECK (echo (0) == 0.5f);
    CHECK (echo (1) == 0);
    r.pass (0.1);
    CHECK (r.lamps[{ 0x94, 0x47 }] == 127);

    for (int v = 64; v < 100; ++v) r.send ("B4 02 " + textOf (Address { (std::uint8_t) v, 0 }).substr (0, 2)), r.pass (0.01);
    CHECK_THAT (echo (0), WithinAbs (99.0 / 127, 0.01));

    r.send ("94 63 7F"); r.send ("94 63 00");
    CHECK (echo (0) == 0);
    CHECK_THAT (r.desk.value (engine::fxAmount (0, engine::Fx::reverb)), WithinAbs (99.0 / 127, 0.01));

    CHECK (r.desk.value (engine::fxAmount (2, engine::Fx::reverb)) == 0);     // the section has no place for deck 3
    r.send ("94 11 7F"); r.send ("94 10 00");
    CHECK (r.desk.value (engine::fxAmount (0, engine::Fx::reverb)) == 0);
    CHECK (r.desk.value (engine::fxAmount (1, engine::Fx::reverb)) > 0.7f);

    // Somebody else switches it off. The button switches it on again, and not off twice.
    r.desk.set (engine::fxAmount (1, engine::Fx::reverb), 0);
    r.pass (0.1);
    CHECK (r.lamps[{ 0x94, 0x47 }] == 0);
    r.send ("94 47 7F");
    CHECK (r.desk.value (engine::fxAmount (1, engine::Fx::reverb)) > 0.7f);
}

TEST_CASE ("Buttons hold and switch values")
{
    Rig r (small);
    r.send ("94 20 7F");
    CHECK (r.desk.value (engine::fxAmount (0, engine::Fx::echo)) == 0.7f);
    r.send ("94 20 00");
    CHECK (r.desk.value (engine::fxAmount (0, engine::Fx::echo)) == 0);

    const auto bass = engine::deckParam (0, engine::DeckParam::bass);
    r.send ("94 21 7F"); r.send ("94 21 00");
    CHECK (r.desk.value (bass) == 0);
    r.pass (0.1);
    CHECK (r.lamps[{ 0x94, 0x21 }] == 127);
    r.send ("94 21 7F");
    CHECK (r.desk.value (bass) == 1);
}

TEST_CASE ("Nothing stays held when a device is unplugged, and values stay")
{
    Rig r (small);
    r.send ("B6 1F 40"); r.send ("B6 1F 42"); r.pass (0.01); r.send ("B6 1F 48");
    const auto crossfader = r.desk.value ({ engine::ParamId::masterScope, 1 });
    r.send ("90 0C 7F");
    r.send ("97 01 7F");
    r.send ("90 3F 7F");
    r.desk.log.clear();
    r.controller.releaseAll();
    CHECK (r.desk.take() == "1 cue up; 1 hotCue 2 up");
    CHECK (r.desk.value ({ engine::ParamId::masterScope, 1 }) == crossfader);
    r.controller.releaseAll();
    CHECK (r.desk.take().empty());
    CHECK (r.play ("90 0B 7F") == "1 play");            // SHIFT isn't held either
}
