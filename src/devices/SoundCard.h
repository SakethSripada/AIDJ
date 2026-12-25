#pragma once

#include "devices/CardStream.h"
#include "devices/SecondCard.h"

namespace spritz::devices
{
/** The sound card of the program: opens what was chosen, and keeps to it. A card that is unplugged leaves the
    music standing, and it goes on when the card is back. Nothing here goes over to another card by itself.

    Message thread only. */
class SoundCard final : private juce::Timer
{
public:
    explicit SoundCard (Player&, DeviceTypes::List = DeviceTypes::ofSystem());
    ~SoundCard() override;

    /** Goes over to these. The music fades out and in, without losing its place. */
    Status open (const CardSettings&);
    void close();
    /** After State::waiting. */
    void resume();

    const CardSettings& settings() const        { return chosen; }
    CardStatus status() const;
    CardOptions options() const;                // of the open card
    DeviceTypes& devices()                      { return types; }

    /** The status or what is plugged in has changed. */
    std::function<void()> onChange;

    /** Compares what is open with what is there. A timer calls it once a second, and tests do. */
    void look();

private:
    Player& player;
    DeviceTypes types;
    CardStream stream { player };
    SecondCard second;
    CardSettings chosen;
    std::unique_ptr<juce::AudioIODevice> device;
    std::string openName, openDriver, problem, secondProblem;
    CardStream::Routing routing;
    bool isWanted = false;                      // until it is closed on purpose
    CardStatus told;

    struct Watch { std::uint32_t blocks = 0; int still = 0; };
    Watch firstWatch, secondWatch;
    static constexpr int looksUntilStuck = 3;

    Status openFirst (juce::AudioIODeviceType&, const std::string& name);
    void openSecond();
    void closeFirst();
    void closeSecond();
    void lose (std::string why);
    void tryAgain();
    static void watch (Watch&, std::uint32_t blocks);
    void compare();
    void tell();
    void timerCallback() override               { look(); }
};
}
