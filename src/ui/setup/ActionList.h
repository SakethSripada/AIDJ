#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** Things that can be done, one below the other: what it is, a line about how it stands, and a button.
    Used where each has a state of its own: imports, agents to connect, models to download. */
class ActionList final : public juce::Component
{
public:
    static constexpr int rowHeight = 46;

    struct Row
    {
        std::string id;
        juce::String title, note, action, second;       // second: a quieter button beside the first
        enum class Mark { none, on, warning } mark = Mark::none;
        float progress = -1;                            // 0 to 1 while something is going on
        bool isEnabled = true;

        bool operator== (const Row&) const = default;
    };

    std::function<void (const std::string& id)> onAction, onSecond;

    void setRows (std::vector<Row>);
    const std::vector<Row>& getRows() const             { return rows; }
    int idealHeight() const                             { return (int) rows.size() * rowHeight; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Buttons { std::unique_ptr<Button> action, second; };
    std::vector<Row> rows;
    std::vector<Buttons> buttons;

    void makeButtons();
};
}
