#include "Fakes.h"
#include "midi/BuiltIn.h"
#include "midi/Mappings.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

using namespace spritz;
using namespace spritz::midi;
using namespace spritz::midi::test;

TEST_CASE ("Every mapping that comes with the program can be read")
{
    const auto all = builtInMappings();
    REQUIRE (all.size() >= 13);

    for (auto& [name, json] : all)
    {
        INFO (name);
        const auto m = readMapping (json);
        if (! m) FAIL_CHECK (m.error().message);
        else
        {
            CHECK_FALSE (m->source.empty());
            CHECK_FALSE (m->tested.empty());
            CHECK (layOut (std::string (json)) == json);
        }
    }
}

namespace
{
/** The mapping of the program for a device with this name. */
Rig rigFor (const std::string& port)
{
    return Rig (Mappings ("").find (port).mapping);
}

std::string hex (Address a, int value)
{
    const auto number = textOf (Address { (std::uint8_t) value, 0 }).substr (0, 2);
    return a.isPitchBend() ? textOf ({ a.status, 0 }) + " " + number : textOf (a) + " " + number;
}

/** What was pressed and not let go. */
std::multiset<std::string> held (const std::vector<std::string>& log)
{
    std::multiset<std::string> down;
    for (auto& l : log)
        if (l.ends_with (" up"))
        {
            const auto what = l.substr (0, l.size() - 3);
            if (const auto i = down.find (what); i != down.end()) down.erase (i);
        }
        else down.insert (l);
    return down;
}
}

TEST_CASE ("Every control of every mapping does something, alone and with SHIFT")
{
    for (auto& [name, json] : builtInMappings())
    {
        const auto mapping = mappingOf (std::string (json));
        for (auto& c : mapping->controls)
        {
            if (! c.at) continue;
            INFO (name << " " << textOf (*c.at) << " " << textOf (c.action));

            for (const auto& at : { c.at, c.shifted })
            {
                if (! at) continue;
                Rig r (mapping);
                r.desk.decks[0].isPlaying = true;
                if (c.mode > 0)
                    for (auto& m : mapping->controls)
                        if (m.action.does == Does::mode && m.action.mode == mapping->modes[(std::size_t) c.mode] && m.place == c.place)
                            r.send (hex (*m.at, 127));

                const auto low = at == c.at ? c.low : c.shiftedLow;
                r.desk.log.clear();
                if (c.reading == Reading::position)
                    for (int v = 0; v < 128; ++v)
                    {
                        r.send (hex (*at, v));
                        if (low) r.send (hex (*low, v));
                        r.pass (0.01);
                    }
                else if (c.reading == Reading::steps)
                    r.send (hex (*at, c.encoding == Encoding::offset64 ? 65 : 1));
                else
                    r.send (hex (*at, 127));

                const auto does = (at == c.shifted && c.shiftAction.does != Does::nothing ? c.shiftAction : c.action).does;
                const bool isInside = does == Does::shift || does == Does::vinyl || does == Does::wheelTouch || does == Does::mode || does == Does::deck
                                   || does == Does::otherDeck || (does >= Does::effect && does <= Does::longer);
                if (! isInside) CHECK_FALSE (r.desk.log.empty());
                if (c.reading == Reading::button) r.send (hex (*at, 0));
                r.controller.releaseAll();
            }
        }
    }
}

TEST_CASE ("Any order of messages leaves nothing held in the end")
{
    std::uint32_t random = 1;
    const auto next = [&random] (std::size_t n) { random = random * 1664525u + 1013904223u; return (random >> 8) % n; };

    for (auto& [name, json] : builtInMappings())
    {
        INFO (name);
        const auto mapping = mappingOf (std::string (json));
        Rig r (mapping);
        for (int i = 0; i < 20000; ++i)
        {
            const auto& c = mapping->controls[next (mapping->controls.size())];
            if (! c.at) continue;
            r.send (hex (c.shifted && next (2) == 0 ? *c.shifted : *c.at, next (3) == 0 ? 0 : (int) next (128)));
            if (i % 50 == 0) r.pass (0.002);
        }

        r.controller.releaseAll();
        std::vector<std::string> buttons;
        for (auto& l : r.desk.log)
        {
            const auto text = l.substr (2, l.ends_with (" up") ? l.size() - 5 : l.npos);
            const auto a = l[1] == ' ' ? readAction (text) : Result<Action> (Error {});
            if (a && a->does == Does::button) buttons.push_back (l);
        }
        CHECK (buttons.size() > 100);
        CHECK (held (buttons).empty());
        CHECK (std::none_of (r.desk.isScratching.begin(), r.desk.isScratching.end(), [] (bool b) { return b; }));
    }
}

//==============================================================================
TEST_CASE ("Pioneer DDJ-400")
{
    auto r = rigFor ("DDJ-400");
    CHECK (r.play ("90 0B 7F") == "1 play");
    CHECK (r.play ("90 0B 00") == "1 play up");
    CHECK (r.play ("91 47 7F") == "2 reverse");
    CHECK (r.play ("91 47 00") == "2 reverse up");
    CHECK (r.play ("97 05 7F") == "1 hotCue 6");
    CHECK (r.play ("9A 05 7F") == "2 clearHotCue 6");
    CHECK (r.play ("99 62 7F") == "2 loop 1");
    CHECK (r.play ("96 47 7F") == "2 load");
    CHECK (r.play ("B6 40 7F") == "browse -1");

    // The fader has its lowest value at the top, where the deck is slowest.
    r.send ("B0 00 40"); r.send ("B0 20 00");
    r.pass (0.01);
    r.send ("B0 00 41"); r.send ("B0 20 00");
    CHECK (r.desk.tempos[0] > 0.5f);

    // A quarter turn of the platter is 0.45 seconds.
    r.send ("91 36 7F");
    for (int i = 0; i < 180; ++i) r.send ("B1 22 41"), r.pass (0.002);
    r.pass (0.5);
    CHECK (std::abs (r.desk.decks[1].seconds - 60.45) < 0.001);
}

TEST_CASE ("Pioneer DDJ-FLX4")
{
    auto r = rigFor ("DDJ-FLX4");
    r.pass (1);
    const auto alive = std::count_if (r.sent.begin(), r.sent.end(), [] (auto& s) { return s.second[0] == 0xf0; });
    CHECK (alive >= 5);
    CHECK (r.play ("90 0E 7F") == "1 reverse");
    CHECK (r.play ("97 43 7F") == "1 muteStem vocals");
    CHECK (r.play ("B6 64 01") == "lists 1");
}

TEST_CASE ("Pioneer DDJ-SB3 has four decks")
{
    auto r = rigFor ("PIONEER DDJ-SB3");
    CHECK (r.play ("93 0B 7F") == "4 play");
    CHECK (r.play ("99 0A 7F") == "3 clearHotCue 3");
    CHECK (r.play ("98 53 7F") == "2 roll 1");
    CHECK (r.play ("96 48 7F") == "3 load");
}

TEST_CASE ("Numark Mixtrack Pro FX")
{
    auto r = rigFor ("Mixtrack Pro FX");
    CHECK (r.play ("91 00 7F") == "2 play");
    CHECK (r.play ("81 00 00") == "2 play up");
    CHECK (r.play ("94 16 7F") == "1 hotCue 3");
    CHECK (r.play ("94 16 00") == "1 hotCue 3 up");
    r.send ("94 0D 7F");
    CHECK (r.play ("94 16 7F") == "1 loop 1");
    CHECK (r.play ("95 16 7F") == "2 hotCue 3");        // each side has its own mode

    r.send ("99 03 7F");                                // echo
    CHECK (r.play ("B9 03 01") == "2 echo=0.5");
    CHECK (r.play ("B9 03 00") == "2 echo=0; let go echo");
}

TEST_CASE ("Numark Mixtrack Platinum FX")
{
    auto r = rigFor ("Mixtrack Platinum FX");
    CHECK (r.play ("93 01 7F") == "4 cue");
    CHECK (r.play ("97 14 7F") == "4 hotCue 1");
    CHECK (r.play ("9F 04 7F") == "3 load");
}

TEST_CASE ("Denon DJ MC7000")
{
    auto r = rigFor ("DENON DJ MC7000");
    r.desk.decks[0].hotCues[0] = 0xff0000;
    r.pass (0.3);
    CHECK (r.lamps[{ 0x94, 0x14 }] == 0x31);            // two bits for each color, and one more
    r.send ("94 07 7F");
    CHECK (r.play ("94 17 7F") == "1 roll 1");
    r.pass (0.1);
    CHECK (r.lamps[{ 0x94, 0x17 }] == 0x20);
    CHECK (r.play ("BF 01 7F") == "browse -10");
    CHECK (r.play ("B2 26 01") == "3 keyUp; 3 keyUp up");
}

TEST_CASE ("Hercules Inpulse 300 and 500")
{
    auto small = rigFor ("DJControl Inpulse 300");
    CHECK (small.play ("92 07 7F") == "2 play");
    CHECK (small.play ("94 06 7F") == "1 seek");
    CHECK (small.play ("97 7A 7F") == "2 jumpBack 32");

    auto big = rigFor ("DJControl Inpulse 500 MIDI");
    CHECK (big.play ("91 07 7F") == "1 play");
    big.send ("90 16 7F");
    CHECK (big.play ("91 07 7F") == "1 play up; 3 play");
    CHECK (big.play ("92 07 7F") == "2 play");

    // Both have the tempo fader the other way round.
    big.send ("B2 08 40"); big.send ("B2 28 00");
    big.pass (0.01);
    big.send ("B2 08 42"); big.send ("B2 28 00");
    CHECK (big.desk.tempos[1] < 0.5f);
}

TEST_CASE ("Pads of eight by eight")
{
    for (const auto* port : { "Launchpad MK2", "Launchpad Mini MK3 LPMiniMK3 MIDI", "Launchpad Mini", "APC MINI" })
    {
        INFO (port);
        auto r = rigFor (port);
        std::map<std::string, int> count;
        for (auto& c : r.controller.mapping().controls) ++count[textOf (c.action)];
        CHECK (count["hotCue 8"] == 2);
        CHECK (count["play"] == 2);
        CHECK (count["sample 8"] == 1);
        CHECK (count["shift"] >= 1);
    }

    auto r = rigFor ("Launchpad MK2");
    CHECK (r.play ("90 51 7F") == "1 hotCue 1");        // 81: the top left
    CHECK (r.play ("90 58 7F") == "2 hotCue 4");
    CHECK (r.play ("90 0B 7F") == "sample 1");
    r.send ("90 13 7F");                                // 19: the lowest of the right column
    CHECK (r.play ("90 52 7F") == "1 clearHotCue 2");
}
