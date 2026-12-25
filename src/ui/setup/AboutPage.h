#pragma once

#include "ui/controls/Button.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
class AboutPage final : public SetupPage
{
public:
    explicit AboutPage (SetupHost&);
    void refresh() override {}
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    std::array<Button, 4> links { Button { "Source code", Icon::link, "Source Code", Button::Face::solid }, Button { "License", Icon::link, "License", Button::Face::solid },
                                  Button { "Credits", Icon::link, "Credits", Button::Face::solid }, Button { "Files of Spritz DJ", Icon::folder, "Show Files", Button::Face::solid } };
};
}
