#include "Fakes.h"
#include "midi/BuiltIn.h"
#include "midi/Mappings.h"
#include <algorithm>
#include <cmath>

using namespace spritz;
using namespace spritz::midi;
using namespace spritz::midi::test;
using Shine = booth::DeckStatus::Lamp;

namespace
{
const std::string lit = R"({ "name": "x", "start": ["F0 01 F7"], "stop": ["F0 02 F7"], "modes": ["a", "b"],
    "colors": { "FF0000": 5, "00FF00": 21, "0000FF": 45, "FFFFFF": 3 }, "controls": [
    { "midi": "90 0B", "shiftMidi": "90 47", "do": "play", "deck": "left", "lamp": true },
    { "midi": "90 72", "do": "otherDeck", "deck": "left" },
    { "midi": "90 73", "do": "mode b", "deck": "left" },
    { "midi": "97 00..07", "do": "hotCue 1..8", "deck": "left", "mode": "a", "lamp": { "colored": true, "off": 1 } },
    { "midi": "97 00", "do": "sync", "deck": "left", "mode": "b", "lamp": true },
    { "lamp": { "midi": "B0 02", "shows": "level", "from": 0, "to": 90 }, "deck": "left" } ] })";
}

TEST_CASE ("Lamps show what is, within 30 ms, and only what has changed is sent")
{
    Rig r (lit);
    r.pass (0.2);
    REQUIRE_FALSE (r.sent.empty());
    CHECK (r.sent[0].second == *readBytes ("F0 01 F7"));
    CHECK (r.lamps[{ 0x90, 0x0b }] == 0);

    r.sent.clear();
    r.pass (1);
    CHECK (r.sent.empty());

    r.desk.decks[0].play = Shine::on;
    const auto since = r.now;
    r.pass (0.1);
    REQUIRE (r.sent.size() == 2);                       // both addresses that the button has
    CHECK (r.sent[1].first - since < 0.03);
    CHECK (r.lamps[{ 0x90, 0x0b }] == 127);
    CHECK (r.lamps[{ 0x90, 0x47 }] == 127);
}

TEST_CASE ("Lamps blink once or twice a second")
{
    for (const auto shine : { Shine::slow, Shine::fast })
    {
        Rig r (lit);
        r.pass (0.1);
        r.desk.decks[0].play = shine;
        r.sent.clear();
        r.pass (10);
        const auto changes = std::count_if (r.sent.begin(), r.sent.end(), [] (auto& s) { return s.second[1] == 0x0b; });
        CHECK (std::abs (changes - (shine == Shine::slow ? 20 : 40)) <= 1);
    }
}

TEST_CASE ("Pads take the nearest of the colors that the device has")
{
    Rig r (lit);
    r.desk.decks[0].hotCues[0] = 0xe0393e;
    r.desk.decks[0].hotCues[1] = 0x3060c0;
    r.desk.decks[0].hotCues[2] = 0x300505;              // dark, but red
    r.pass (0.2);
    CHECK (r.lamps[{ 0x97, 0 }] == 5);
    CHECK (r.lamps[{ 0x97, 1 }] == 45);
    CHECK (r.lamps[{ 0x97, 2 }] == 5);
    CHECK (r.lamps[{ 0x97, 3 }] == 1);

    // In the other mode the first pad is something else, and the others are nothing.
    r.send ("90 73 7F");
    r.desk.decks[0].sync = true;
    r.pass (0.1);
    CHECK (r.lamps[{ 0x97, 0 }] == 127);
    CHECK (r.lamps[{ 0x97, 1 }] == 0);

    r.send ("90 72 7F");                                // deck 3, whose pads are in the first mode
    r.pass (0.1);
    CHECK (r.lamps[{ 0x97, 0 }] == 1);
}

TEST_CASE ("A lamp that the device changed by itself is sent again after the button is let go")
{
    Rig r (lit);
    r.pass (0.1);
    r.sent.clear();
    r.send ("90 0B 7F");
    r.pass (0.05);
    r.send ("90 0B 00");
    r.pass (0.05);
    CHECK (std::any_of (r.sent.begin(), r.sent.end(), [] (auto& s) { return s.second == Bytes { 0x90, 0x0b, 0 }; }));
}

TEST_CASE ("One lamp changes at most fifty times a second, and buttons go before meters")
{
    Rig r (lit);
    r.pass (0.1);
    r.sent.clear();
    for (int i = 0; i < 1000; ++i)
    {
        r.desk.decks[0].level = (float) (i % 90) / 90;
        r.pass (0.001);
    }
    CHECK (r.sent.size() <= 51);
    CHECK (r.sent.size() >= 30);

    Outbox box (100);
    for (int n = 0; n < 60; ++n) box.show ({ 0xb0, (std::uint8_t) n }, 5, Outbox::Priority::meter);
    for (int n = 0; n < 10; ++n) box.show ({ 0x90, (std::uint8_t) n }, 5, Outbox::Priority::button);
    const auto first = box.take (1);
    REQUIRE (first.size() >= 10);
    for (int n = 0; n < 10; ++n) CHECK (first[(std::size_t) n][0] == 0x90);
}

TEST_CASE ("A slow port isn't sent more than it takes, and everything arrives")
{
    Outbox box (400);
    std::size_t sent = 0;
    for (int i = 0; i < 1000; ++i)
    {
        for (int n = 0; n < 100; ++n) box.show ({ 0x90, (std::uint8_t) n }, (i / 3 + n) % 128, Outbox::Priority::button);
        sent += box.take (1 + i * 0.001).size();
    }
    CHECK (sent <= 430);
    CHECK (sent >= 380);

    for (int i = 0; i < 400; ++i) box.take (2 + i * 0.001);
    CHECK (box.isEmpty());
}

TEST_CASE ("All lamps are right half a second after plugging in, and dark in the end")
{
    for (auto& [name, json] : builtInMappings())
    {
        INFO (name);
        const auto mapping = mappingOf (std::string (json));
        Rig r (mapping);
        for (auto& d : r.desk.decks) d.play = Shine::on, d.isPlaying = true;
        r.pass (0.5);
        // Those that say again and again that they are there are never done.
        if (mapping->keepAliveSeconds == 0) CHECK (r.controller.isDrained());

        const auto lamps = r.lamps;
        r.lamps.clear();
        r.controller.refresh();
        r.pass (0.5);
        CHECK (r.lamps == lamps);

        r.controller.finish();
        r.sent.clear();
        r.pass (0.5);
        CHECK (r.controller.isDrained());
        for (auto& c : mapping->controls)
            if (c.lamp)
                for (auto& at : c.lamp->at) CHECK (r.lamps[at] == mapping->dark);
        if (! mapping->stop.empty()) CHECK (r.sent.back().second == mapping->stop.back());
    }
}
