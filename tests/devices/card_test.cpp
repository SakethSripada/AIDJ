#include "Allocations.h"
#include "FakeCards.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

namespace spritz::test
{
namespace
{
using State = devices::CardStatus::State;
using Catch::Approx;

struct Desk
{
    CountingPlayer player;
    FakeType* type = new FakeType();
    std::unique_ptr<devices::SoundCard> card;

    explicit Desk (std::vector<FakeCard> cards)
    {
        for (auto& c : cards) type->plug (std::move (c));
        devices::DeviceTypes::List list;
        list.add (type);
        card = std::make_unique<devices::SoundCard> (player, std::move (list));
    }

    FakeCard& at (const std::string& name)      { return type->cards.at (name); }
    void lookFor (int seconds)                  { for (int i = 0; i < seconds; ++i) card->look(); }
};

FakeCard speakers()     { return { .name = "Laptop" }; }
FakeCard usbCard (int outputs = 4)     { return { .name = "Interface", .outputs = outputs, .inputs = 2 }; }
}

TEST_CASE ("Each bus goes to its channels", "[devices]")
{
    Desk desk ({ speakers(), usbCard (8) });
    devices::CardSettings s;
    s.output = "Interface";
    s.cue = 4;
    s.booth = 6;
    s.mic = "Interface";
    REQUIRE (desk.card->open (s));

    auto& card = desk.at ("Interface");
    card.micLevel = 0.3f;
    card.run (20);
    REQUIRE (card.heard.size() == 6);           // only the pairs in use are opened
    CHECK (card.heard[0].back() == Approx (0.5f));
    CHECK (card.heard[1].back() == Approx (0.5f));
    CHECK (card.heard[2].back() == Approx (0.25f));
    CHECK (card.heard[4].back() == Approx (0.125f));
    CHECK (desk.player.mic == Approx (0.3f));
    CHECK (card.heard[0].front() < 0.01f);      // it fades in

    const auto status = desk.card->status();
    CHECK (status.state == State::running);
    CHECK (status.hasCue);
    CHECK (status.hasBooth);
    CHECK (status.hasMic);
}

TEST_CASE ("The cue is never mixed into the master of a card with two outputs", "[devices]")
{
    Desk desk ({ speakers() });
    REQUIRE (desk.card->open ({}));
    auto& card = desk.at ("Laptop");
    card.run (20);
    REQUIRE (card.heard.size() == 2);
    CHECK (card.heard[0].back() == Approx (0.5f));
    CHECK_FALSE (desk.card->status().hasCue);
}

TEST_CASE ("With a splitter cable the master is left and the headphones right", "[devices]")
{
    Desk desk ({ speakers() });
    devices::CardSettings s;
    s.split = true;
    REQUIRE (desk.card->open (s));
    auto& card = desk.at ("Laptop");
    card.run (20);
    REQUIRE (card.heard.size() == 2);
    CHECK (card.heard[0].back() == Approx (0.5f));
    CHECK (card.heard[1].back() == Approx (0.25f));
    CHECK (card.heard[1].front() < 0.01f);
    CHECK (desk.card->status().hasCue);
    CHECK (desk.card->status().isSplit);
}

TEST_CASE ("Music waits for a card that was unplugged, and never moves to the laptop", "[devices]")
{
    Desk desk ({ speakers(), usbCard() });
    devices::CardSettings s;
    s.output = "Interface";
    REQUIRE (desk.card->open (s));
    desk.at ("Interface").run (50);
    desk.card->look();
    const auto position = desk.player.position;

    desk.type->unplug ("Interface");
    CHECK (desk.card->status().state == State::lost);
    CHECK (desk.card->status().problem == "Interface was disconnected");
    desk.lookFor (5);
    CHECK (desk.at ("Laptop").timesOpened == 0);
    CHECK (desk.player.position == position);

    desk.type->plugAgain ("Interface");
    CHECK (desk.card->status().state == State::running);
    auto& card = desk.at ("Interface");
    card.run (10);
    CHECK (desk.player.position == position + 10 * card.block);
    CHECK (card.heard[0].front() < 0.01f);
    CHECK (card.heard[0].back() == Approx (0.5f));
}

TEST_CASE ("The card that the system uses is followed while the old one is there, and not when it was pulled out", "[devices]")
{
    Desk desk ({ speakers(), usbCard() });
    desk.type->usual = "Interface";
    REQUIRE (desk.card->open ({}));
    CHECK (desk.card->status().name == "Interface");

    desk.type->usual = "Laptop";
    desk.at ("Interface").run (1);
    desk.card->look();
    CHECK (desk.card->status().name == "Laptop");

    desk.type->unplug ("Laptop");
    CHECK (desk.type->usual == "Interface");
    CHECK (desk.card->status().state == State::lost);
    CHECK (desk.card->status().name == "Laptop");
    CHECK (desk.at ("Interface").callback == nullptr);
}

TEST_CASE ("A card that stops asking for sound counts as lost, and is opened again", "[devices]")
{
    Desk desk ({ usbCard() });
    REQUIRE (desk.card->open ({}));
    auto& card = desk.at ("Interface");
    card.run (5);
    desk.card->look();
    card.refuses = true;
    desk.lookFor (3);
    CHECK (desk.card->status().state == State::lost);
    card.refuses = false;
    desk.card->look();
    CHECK (desk.card->status().state == State::running);
    CHECK (card.timesOpened == 2);
}

TEST_CASE ("After a long interruption it stays silent until somebody goes on", "[devices]")
{
    static std::uint64_t now = 0;
    now = 1000000000u;
    CountingPlayer player;
    devices::CardStream stream (player);
    stream.clock = [] () noexcept -> std::uint64_t { return now; };
    stream.resume();

    FakeCard card { .name = "Card" };
    FakeDevice device (card);
    juce::BigInteger outputs;
    outputs.setRange (0, 2, true);
    device.open ({}, outputs, 48000, 256);
    device.start (&stream);
    const auto play = [&] { card.run (1); now += 5333333u; };
    for (int i = 0; i < 20; ++i) play();
    const auto position = player.position;

    now += 9'000'000'000u;
    for (int i = 0; i < 5; ++i) play();
    CHECK (player.position == position + 5 * 256);
    CHECK_FALSE (stream.isWaiting());

    now += 11'000'000'000u;
    for (int i = 0; i < 5; ++i) play();
    CHECK (stream.isWaiting());
    CHECK (player.position == position + 5 * 256);
    CHECK (card.heard[0].back() == 0.0f);

    stream.resume();
    for (int i = 0; i < 10; ++i) play();
    CHECK (player.position == position + 15 * 256);
    CHECK (card.heard[0].back() == Approx (0.5f));
}

TEST_CASE ("Headphones can be a card of their own, and their loss doesn't touch the master", "[devices]")
{
    Desk desk ({ usbCard (2), speakers() });
    devices::CardSettings s;
    s.output = "Interface";
    s.headphones = "Laptop";
    REQUIRE (desk.card->open (s));
    auto &first = desk.at ("Interface"), &second = desk.at ("Laptop");
    CHECK (desk.card->status().headphones == "Laptop");
    CHECK (desk.card->status().hasCue);

    for (int i = 0; i < 60; ++i) { first.run (1); second.run (1); }
    CHECK (first.heard[0].back() == Approx (0.5f));
    CHECK (second.heard[0].back() == Approx (0.25f).margin (0.01));

    desk.type->unplug ("Laptop");
    desk.card->look();
    CHECK (desk.card->status().state == State::running);
    CHECK_FALSE (desk.card->status().hasCue);
    CHECK (desk.card->status().headphonesProblem == "It was disconnected");
    const auto position = desk.player.position;
    first.run (3);
    CHECK (desk.player.position == position + 3 * first.block);

    desk.type->plugAgain ("Laptop");
    CHECK (desk.card->status().hasCue);
}

TEST_CASE ("The audio thread doesn't allocate", "[devices]")
{
    CountingPlayer player;
    devices::CardStream stream (player);
    devices::ClockBridge bridge;
    bridge.prepare (48000, 256, 44100, 256);
    FakeCard card { .name = "Card", .outputs = 4 };
    FakeDevice device (card);
    juce::BigInteger outputs;
    outputs.setRange (0, 4, true);
    device.open ({}, outputs, 48000, 256);
    device.start (&stream);
    stream.setBridge (&bridge);

    std::array<std::vector<float>, 4> data;
    std::array<float*, 4> pointers {};
    for (std::size_t c = 0; c < 4; ++c) { data[c].resize (1024); pointers[c] = data[c].data(); }
    CHECK (allocationsIn ([&]
    {
        for (int i = 0; i < 100; ++i)
        {
            stream.audioDeviceIOCallbackWithContext (nullptr, 0, pointers.data(), 4, 1024, {});     // more than was announced
            bridge.read (pointers[2], pointers[3], 256, devices::steadyNow());
        }
    }) == 0);
    CHECK (player.position == 100 * 1024);
}

TEST_CASE ("Settings survive being written down", "[devices]")
{
    devices::CardSettings s;
    s.driver = "CoreAudio";
    s.output = "Traktor \"X1\" \xc3\xbc";
    s.rate = 96000;
    s.buffer = 128;
    s.cue = devices::CardSettings::none;
    s.booth = 4;
    s.split = true;
    s.mic = "Mic";
    s.micIsStereo = true;
    CHECK (devices::CardSettings::fromText (s.toText()) == s);
    CHECK (devices::CardSettings::fromText ("rubbish") == devices::CardSettings());
}
}
