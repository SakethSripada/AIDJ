#pragma once

#include "session/Session.h"
#include "ui/controls/Segmented.h"

namespace spritz::ui
{
/** Appears once for each new agent, over the Next panel: who it is, and what it may do. The music and the rest of the
    window go on, and until somebody answers the agent only watches. */
class AgentCard final : public juce::Component
{
public:
    static constexpr int width = 344, height = 168;

    AgentCard();

    std::function<void (std::uint64_t connection, session::Permission)> onAnswer;

    void show (const session::AgentInfo&);
    std::uint64_t connection() const            { return asked.connection; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    session::AgentInfo asked;
    Segmented choice;
    Button allow { "Allow", Icon::none, "Allow", Button::Face::solid }, notNow { "Only watch", Icon::none, "Only Watch" };
};
}
