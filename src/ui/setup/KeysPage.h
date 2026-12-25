#pragma once

#include "ui/setup/Page.h"

namespace spritz::ui
{
/** What the keys of the keyboard do. */
class KeysPage final : public SetupPage
{
public:
    explicit KeysPage (SetupHost&);
    void refresh() override {}
    void paint (juce::Graphics&) override;

private:
    struct Row { juce::String name, keys; };
    std::vector<Row> rows;
};
}
