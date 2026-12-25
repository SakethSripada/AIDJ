#pragma once

#include "ui/Source.h"
#include "ui/agent/PanelList.h"
#include "ui/controls/Button.h"
#include "ui/controls/SearchField.h"
#include "ui/controls/TextTabs.h"

namespace spritz::ui
{
/** What the agent is about to do and why, the tracks to come, and what was changed by whom. */
class NextPanel final : public juce::Component, public HintSource
{
public:
    enum class Page { next, queue, log };

    NextPanel (Source&, const PlannedMoves&);

    std::function<void (double setBeat)> onLook;
    std::function<void (const juce::String&)> onProblem;

    void showPage (Page);
    Page getPage() const                        { return page; }
    void showMix (int id);                      // its steps, under Next
    void frame();

    void paint (juce::Graphics&) override;
    void resized() override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override     { return { "What the agent does next", {} }; }

private:
    Source& source;
    const PlannedMoves& moves;
    Page page = Page::next;
    TextTabs tabs { { "Next", "Queue", "Log" }, "Pages" };
    PanelList list;
    Button keepPlaying { "Keep playing", Icon::none, "Keep playing", Button::Face::solid };
    Button mixSooner { "Mix sooner", Icon::none, "Mix sooner", Button::Face::solid };
    Button skipNext { "Skip next", Icon::none, "Skip next", Button::Face::solid };
    Button undo { "Undo", Icon::undo, "Undo", Button::Face::solid };
    SearchField note { "Note to the agent", "Tell the agent something" };
    Button accept { "Accept", Icon::none, "Accept", Button::Face::solid }, decline { "Decline", Icon::none, "Decline", Button::Face::solid };
    int proposal = 0;
    juce::String proposalText, proposalWhy;

    static constexpr int proposalHeight = 74;
    void updateProposal();
    void openSoonerMenu();
    void edit (const juce::String& script, const juce::String& label);
    const plan::Mix* nextMix() const;
    juce::Rectangle<int> proposalArea() const   { return { 6, 32, getWidth() - 12, proposalHeight }; }
};
}
