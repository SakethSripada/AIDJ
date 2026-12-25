#include "SilentDesk.h"
#include "ui/setup/ControllersPage.h"
#include "ui/setup/DemoSetup.h"
#include "ui/setup/SettingsPanel.h"
#include "ui/theme/LookAndFeel.h"
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using Tab = ui::SettingsPanel::Tab;

namespace
{
template <class Type>
Type* named (juce::Component& parent, const juce::String& name)
{
    for (auto* child : parent.getChildren())
    {
        if (auto* found = dynamic_cast<Type*> (child); found != nullptr && (found->getName() == name || found->getTitle() == name)) return found;
        if (auto* found = named<Type> (*child, name)) return found;
    }
    return nullptr;
}

ui::Dropdown& menu (ui::SettingsPanel& p, Tab t, const juce::String& name)
{
    auto* found = named<ui::Dropdown> (p.page (t), name);
    REQUIRE (found != nullptr);
    return *found;
}

int idOf (const ui::Dropdown& d, const juce::String& text)
{
    for (auto& item : d.getItems()) if (item.text == text) return item.id;
    return 0;
}
}

TEST_CASE ("two outputs never go to the same place", "[setup]")
{
    ui::LookAndFeel look;
    ui::DemoSetup demo;
    ui::SettingsPanel panel (demo);
    auto& master = menu (panel, Tab::audio, "Master");
    auto& headphones = menu (panel, Tab::audio, "Headphones");
    auto& booth = menu (panel, Tab::audio, "Booth");
    CHECK (idOf (headphones, "Outputs 1 and 2") == 0);

    master.choose (idOf (master, "Outputs 3 and 4"));
    CHECK (demo.settings.master == 2);
    CHECK (demo.settings.cue == demo.settings.none);
    headphones.choose (idOf (headphones, "Outputs 1 and 2"));
    CHECK (demo.settings.cue == 0);
    booth.choose (idOf (booth, "Outputs 1 and 2"));
    CHECK (demo.settings.booth == 0);
    CHECK (demo.settings.cue == demo.settings.none);
}

TEST_CASE ("headphones can have a card of their own", "[setup]")
{
    ui::DemoSetup demo;
    ui::SettingsPanel panel (demo);
    auto& headphones = menu (panel, Tab::audio, "Headphones");
    headphones.choose (idOf (headphones, "Mira's AirPods"));
    CHECK (demo.settings.headphones == "Mira's AirPods");
    CHECK (headphones.getSelected() == idOf (headphones, "Mira's AirPods"));
    headphones.choose (idOf (headphones, "None"));
    CHECK (demo.settings.headphones.empty());
}

TEST_CASE ("one stereo output can carry master and headphones", "[setup]")
{
    ui::DemoSetup demo;
    ui::SettingsPanel panel (demo);
    auto& headphones = menu (panel, Tab::audio, "Headphones");
    const auto* split = "The right side of the master, for a splitter cable";
    headphones.choose (idOf (headphones, split));
    CHECK (demo.settings.split);
    CHECK (demo.settings.cue == demo.settings.none);
    CHECK (headphones.getSelected() == idOf (headphones, split));
    headphones.choose (idOf (headphones, "Mira's AirPods"));
    CHECK_FALSE (demo.settings.split);
}

TEST_CASE ("another card starts with its own usual values", "[setup]")
{
    ui::DemoSetup demo;
    demo.settings.rate = 48000;
    demo.settings.master = 2;
    demo.settings.mic = "DDJ-FLX4";
    ui::SettingsPanel panel (demo);
    auto& card = menu (panel, Tab::audio, "Sound card");
    card.choose (idOf (card, "MacBook Pro Speakers"));
    CHECK (demo.settings.output == "MacBook Pro Speakers");
    CHECK (demo.settings.rate == 0);
    CHECK (demo.settings.master == 0);
    CHECK (demo.settings.mic == "DDJ-FLX4");
}

TEST_CASE ("a card that isn't there stays chosen", "[setup]")
{
    ui::DemoSetup demo;
    demo.settings.output = "Traktor Z1";
    ui::SettingsPanel panel (demo);
    auto& card = menu (panel, Tab::audio, "Sound card");
    CHECK (card.getSelected() == idOf (card, "Traktor Z1 (not connected)"));
}

TEST_CASE ("every page can be shown and reached with the arrows", "[setup]")
{
    ui::DemoSetup demo;
    ui::SettingsPanel panel (demo);
    panel.show (Tab::audio);
    for (int i = 0; i < 10; ++i) panel.keyPressed (juce::KeyPress (juce::KeyPress::downKey));
    CHECK (panel.shown() == Tab::about);
    panel.show (Tab::controllers);              // there is no such page here
    CHECK (panel.shown() == Tab::audio);
}

TEST_CASE ("a control is learned from what it sends", "[setup]")
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("spritz-learn", {});
    ui::DemoSetup demo;
    test::SilentDesk desk;
    midi::Controllers controllers (desk, folder.getFullPathName().toStdString());
    controllers.connect ("x", "Some Box");
    double time = 0;
    auto page = std::make_unique<ui::ControllersPage> (demo, controllers, ui::ControllersPage::Ports { [&] { return time; } });
    auto& devices = *page;
    ui::SettingsPanel panel (demo, std::move (page));
    panel.show (Tab::controllers);
    devices.learn ("x");

    auto* assign = named<ui::Button> (devices, "Assign");
    REQUIRE (assign != nullptr);
    CHECK_FALSE (assign->isVisible());
    for (const std::uint8_t velocity : { 127, 0 })
    {
        const std::array<std::uint8_t, 3> message { 0x90, 11, velocity };
        controllers.receive ("x", message, time += 0.1);
    }
    time += 2;
    devices.refresh();
    REQUIRE (assign->isVisible());

    auto* action = named<ui::Dropdown> (devices, "What it does");
    REQUIRE (action != nullptr);
    action->choose (idOf (*action, "Play"));
    assign->onClick();
    CHECK_FALSE (assign->isVisible());
    CHECK (controllers.devices().front().isOwn);
    CHECK (controllers.mappingOf ("x").find ("play") != std::string::npos);

    // Leaving the page ends it.
    panel.show (Tab::about);
    controllers.receive ("x", std::array<std::uint8_t, 3> { 0x90, 12, 127 }, time);
    CHECK_FALSE (controllers.learned (time + 5));
    folder.deleteRecursively();
}
