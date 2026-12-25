#include "SilentDesk.h"
#include "app/QuitCard.h"
#include "platform/MessageThread.h"
#include "ui/setup/AgentCard.h"
#include "ui/setup/ControllersPage.h"
#include "ui/setup/DemoSetup.h"
#include "ui/setup/SettingsPanel.h"
#include "ui/theme/LookAndFeel.h"
#include <iostream>

namespace
{
using namespace spritz;
using Tab = ui::SettingsPanel::Tab;

juce::File folder;

void draw (juce::Component& c, const juce::String& name)
{
    const auto image = c.createComponentSnapshot (c.getLocalBounds(), true, 2.0f, juce::SoftwareImageType());
    const auto file = folder.getChildFile (name + ".png");
    file.deleteFile();
    juce::FileOutputStream out (file);
    juce::PNGImageFormat().writeImageToStream (image, out);
    std::cout << name << "\n";
}

/** A knob that is turned all the way, as a controller sends it. */
void turnKnob (midi::Controllers& controllers)
{
    controllers.startLearning ("1");
    for (int i = 0; i < 60; ++i)
    {
        const std::array<std::uint8_t, 3> message { 0xb0, 0x2a, (std::uint8_t) (i * 2) };
        controllers.receive ("1", message, 0.01 * i);
    }
}
}

int main (int argc, char* argv[])
{
    const spritz::MessageThread messageThread;
    if (argc < 2) { std::cerr << "spritz_app_shots <folder>\n"; return 1; }
    folder = juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]);
    folder.createDirectory();
    ui::LookAndFeel lookAndFeel;
    juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);

    {
        ui::DemoSetup demo;
        test::SilentDesk desk;
        midi::Controllers controllers (desk, folder.getChildFile ("controllers").getFullPathName().toStdString());
        controllers.connect ("1", "DDJ-400");
        controllers.connect ("2", "Unknown Thing");
        double time = 0.6;
        auto page = std::make_unique<ui::ControllersPage> (demo, controllers, ui::ControllersPage::Ports { [&] { return time; } });
        auto& devices = *page;
        ui::SettingsPanel panel (demo, std::move (page));

        const auto show = [&] (Tab tab, const char* name) { panel.show (tab); draw (panel, name); };
        show (Tab::audio, "audio");
        show (Tab::library, "library");
        show (Tab::controllers, "controllers");
        show (Tab::keys, "keys");
        show (Tab::agents, "agents");
        show (Tab::recording, "recording");
        show (Tab::stems, "stems");
        show (Tab::about, "about");

        panel.show (Tab::controllers);
        devices.learn ("1");
        draw (panel, "controllers-listening");
        turnKnob (controllers);
        time = 5;
        devices.refresh();
        draw (panel, "controllers-learned");

        // When things aren't as they should be.
        demo.settings = {};
        demo.settings.headphones = "Mira's AirPods";
        demo.status.name = "MacBook Pro Speakers";
        demo.status.latency = 0.19;
        demo.status.hasCue = false;
        demo.status.headphonesProblem = "it isn't connected";
        demo.status.overloads = 3;
        demo.options.outputs = { "1", "2" };
        demo.connected.clear();
        demo.problem = "another copy of Spritz DJ is running";
        demo.programs[1].note = "claude says: there is already a server with this name";
        demo.modelList[0].state = ui::ModelInfo::State::failed;
        demo.modelList[0].problem = "The download failed: no connection";
        demo.stems = 0;
        demo.folders = { "/Users/mira/Music/Promos", "/Volumes/Old drive/Sets" };
        demo.imports[ui::SetupHost::Import::rekordbox] = { "The file isn't a collection of rekordbox", false, true, 0 };
        demo.tracks = 0;
        show (Tab::audio, "audio-problems");
        show (Tab::library, "library-problems");
        show (Tab::agents, "agents-problems");
        show (Tab::stems, "stems-problems");
        demo.status = {};
        demo.status.problem = "DDJ-FLX4 is used by another program";
        demo.options = {};
        show (Tab::audio, "audio-closed");
        controllers.disconnect ("1");
        controllers.disconnect ("2");
        show (Tab::controllers, "controllers-none");
    }

    session::AgentInfo agent;
    agent.name = "Claude";
    agent.client = "Claude Desktop";
    ui::AgentCard card;
    card.show (agent);
    draw (card, "agent-card");

    app::QuitCard quit;
    quit.setSize (600, 300);
    draw (quit, "quit-card");
    juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
}
