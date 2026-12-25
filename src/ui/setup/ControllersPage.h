#pragma once

#include "midi/Controllers.h"
#include "ui/setup/ActionList.h"
#include "ui/setup/Dropdown.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
/** Shown while a device is being learned: which control was moved, and what it is to do. */
class LearnPanel final : public juce::Component
{
public:
    static constexpr int height = 128;

    explicit LearnPanel (midi::Controllers&);

    /** `now` is on the clock of the ports. */
    void refresh (double now);
    void begin (juce::String device);
    std::function<void()> onDone;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    midi::Controllers& controllers;
    juce::String device, said;                  // said: what became of the last one
    bool isProblem = false;
    std::optional<midi::Learned> learned;
    std::vector<std::string> actions;           // those that suit the control
    Dropdown action { "What it does" }, deck { "Deck" };
    Button assign { "Assign", Icon::none, "Assign", Button::Face::solid }, again { "Another control", Icon::none, "Another Control" },
           done { "Done", Icon::none, "Done", Button::Face::solid };

    void offer (const midi::Learned&);
    void store();
};

/** The controllers that are plugged in, and teaching the program what their controls do. */
class ControllersPage final : public SetupPage
{
public:
    struct Ports
    {
        std::function<double()> now;
        std::function<std::vector<std::string>()> problems = [] { return std::vector<std::string>(); };
    };

    ControllersPage (SetupHost&, midi::Controllers&, Ports);
    ~ControllersPage() override                 { controllers.stopLearning(); }

    void learn (const std::string& id);
    void refresh() override;
    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override           { if (! isVisible()) stop(); }

private:
    midi::Controllers& controllers;
    Ports ports;
    ActionList devices;
    LearnPanel panel;
    std::string learning;                       // the device
    juce::StringArray notes;
    juce::String problem;
    std::vector<midi::Controllers::Device> known;

    void stop();
};

/** "hotCue 3" as "Hot cue 3", and "low" as "Low". */
juce::String nameOfAction (const std::string&);
}
