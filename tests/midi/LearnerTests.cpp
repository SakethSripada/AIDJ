#include "Fakes.h"
#include "midi/Controllers.h"
#include <filesystem>

using namespace spritz;
using namespace spritz::midi;
using namespace spritz::midi::test;
using Kind = Learned::Kind;

namespace
{
struct Ear
{
    Learner learner;
    double now = 5;

    void hear (std::uint8_t status, std::uint8_t number, int value, double wait = 0.02)
    {
        learner.hear ({ { status, number }, value }, now);
        now += wait;
    }

    Learned result()
    {
        const auto r = learner.result (now + 0.3);
        REQUIRE (r);
        return *r;
    }
};
}

TEST_CASE ("A button is learned from a press and a release")
{
    Ear e;
    e.hear (0x91, 0x0b, 127);
    CHECK_FALSE (e.learner.result (e.now + 0.3));
    e.hear (0x91, 0x0b, 0);
    CHECK (e.result().kind == Kind::button);

    Ear cc;
    cc.hear (0xb0, 0x20, 127, 0.2);
    cc.hear (0xb0, 0x20, 0);
    CHECK (cc.result().kind == Kind::button);
    const auto json = controlFor (cc.result(), *readAction ("play"), "1");
    REQUIRE (json);
    CHECK (*json == R"({"midi":"B0 20","do":"play","deck":"1","as":"button","lamp":true})");
}

TEST_CASE ("Knobs are learned with 7 and with 14 bits")
{
    Ear e;
    for (int v = 20; v < 60; ++v) e.hear (0xb0, 0x13, v);
    CHECK_FALSE (e.learner.result (e.now));             // it is still moving
    CHECK (e.result().kind == Kind::knob);
    CHECK_FALSE (e.result().low);

    for (const int distance : { 32, -32, 0x6e })        // the last as on the Denon MC7000: 09 and 77
        for (const bool highFirst : { true, false })
        {
            const auto high = (std::uint8_t) (distance == -32 ? 0x29 : 0x09), low = (std::uint8_t) (high + distance);
            Ear p;
            for (int v = 3000; v < 6000; v += 37)
            {
                if (highFirst) p.hear (0xb0, high, v / 128, 0.0003);
                p.hear (0xb0, low, v % 128, highFirst ? 0.01 : 0.0003);
                if (! highFirst) p.hear (0xb0, high, v / 128, 0.01);
            }
            const auto r = p.result();
            CHECK (r.kind == Kind::knob);
            REQUIRE (r.low);
            // 32 apart, the lower number is the upper half: so the standard says.
            if (distance != -32)
            {
                CHECK (r.at.number == high);
                CHECK (r.low->number == low);
            }
        }

    Ear b;
    for (int v = 0; v < 5000; v += 100) b.hear (0xe0, 0, v);
    CHECK (b.result().kind == Kind::knob);
}

TEST_CASE ("Every encoding of a knob without ends is found out")
{
    struct Case { Encoding encoding; int right, left; };
    for (const auto c : { Case { Encoding::twosComplement, 1, 127 }, Case { Encoding::offset64, 65, 63 }, Case { Encoding::signBit, 1, 65 },
                          Case { Encoding::onesComplement, 1, 126 }, Case { Encoding::onOff, 127, 0 } })
    {
        INFO (nameOf (c.encoding));
        Ear e;
        for (int i = 0; i < 6; ++i) e.hear (0xb6, 0x40, c.right, 0.08);
        for (int i = 0; i < 6; ++i) e.hear (0xb6, 0x40, c.left, 0.08);
        const auto r = e.result();
        CHECK (r.kind == Kind::encoder);
        CHECK (r.encoding == c.encoding);
        CHECK (r.isCertain);
        CHECK_FALSE (r.isInverted);
    }

    // A device that calls left what others call right.
    Ear e;
    for (int i = 0; i < 6; ++i) e.hear (0xb6, 0x40, 127, 0.08);
    for (int i = 0; i < 6; ++i) e.hear (0xb6, 0x40, 1, 0.08);
    CHECK (e.result().isInverted);
}

TEST_CASE ("A wheel is learned with the sensor on its top")
{
    Ear e;
    e.hear (0x90, 0x36, 127, 0.01);
    for (int i = 0; i < 200; ++i) e.hear (0xb0, 0x22, 65 + i % 3, 0.003);
    e.hear (0x90, 0x36, 0);
    const auto r = e.result();
    CHECK (r.kind == Kind::wheel);
    CHECK (r.encoding == Encoding::offset64);
    REQUIRE (r.touch);
    CHECK (r.touch->number == 0x36);
    CHECK (textOf (likelyAction (r)) == "wheel");
}

TEST_CASE ("What a control can't do is refused in words")
{
    Learned button;
    button.at = { 0x90, 1 };
    CHECK_FALSE (controlFor (button, *readAction ("low"), "1"));
    CHECK_FALSE (controlFor (button, *readAction ("play"), ""));         // which deck?
    CHECK (controlFor (button, *readAction ("open"), ""));

    Learned knob;
    knob.kind = Kind::knob;
    knob.at = { 0xb0, 1 };
    CHECK_FALSE (controlFor (knob, *readAction ("play"), "1"));
    CHECK_FALSE (controlFor (knob, *readAction ("wheel"), "1"));
    CHECK (controlFor (knob, *readAction ("low"), "left"));
}

TEST_CASE ("A device that is not known can be taught while it is plugged in")
{
    const auto folder = std::filesystem::temp_directory_path() / "spritz-midi-learn";
    std::filesystem::remove_all (folder);
    FakeDesk desk;
    Controllers c (desk, folder.string());
    c.connect ("a", "Box");
    REQUIRE (c.devices().size() == 1);
    CHECK (c.devices()[0].isGeneric);

    const auto send = [&] (Bytes b, double now) { c.receive ("a", b, now); };
    c.startLearning ("a");
    send ({ 0x95, 0x01, 0x7f }, 1);
    send ({ 0x95, 0x01, 0x00 }, 1.1);
    CHECK (desk.take().empty());
    const auto button = c.learned (1.2);
    REQUIRE (button);
    REQUIRE (c.assign (*button, *readAction ("play"), "2"));

    c.learnAgain();
    send ({ 0x95, 0x02, 0x7f }, 2);
    for (int i = 0; i < 100; ++i) send ({ 0xb5, 0x02, 0x01 }, 2.01 + i * 0.003);
    send ({ 0x95, 0x02, 0x00 }, 2.4);
    const auto wheel = c.learned (3);
    REQUIRE (wheel);
    REQUIRE (c.assign (*wheel, *readAction ("wheel"), "2"));
    c.stopLearning();

    CHECK_FALSE (c.devices()[0].isGeneric);
    CHECK (c.devices()[0].isOwn);
    send ({ 0x95, 0x01, 0x7f }, 4);
    CHECK (desk.take() == "2 play");
    send ({ 0x95, 0x02, 0x7f }, 4.1);
    CHECK (desk.isScratching[1]);

    // The device is gone: nothing goes on being held.
    c.disconnect ("a");
    CHECK (desk.take() == "2 play up; 2 endScratch");
    CHECK (c.devices().empty());
    std::filesystem::remove_all (folder);
}
