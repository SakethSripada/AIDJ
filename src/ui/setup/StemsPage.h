#pragma once

#include "ui/setup/ActionList.h"
#include "ui/setup/Page.h"

namespace spritz::ui
{
/** The models that take tracks apart and find their beats. They are too large to come with the program. */
class StemsPage final : public SetupPage
{
public:
    explicit StemsPage (SetupHost&);
    void refresh() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    ActionList models, disk;
    std::vector<ModelInfo> known;
};
}
