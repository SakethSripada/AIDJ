#pragma once

#include "ui/controls/Button.h"

namespace spritz::ui
{
/** Folders with a button to remove each and one to add more. */
class FolderList final : public juce::Component
{
public:
    static constexpr int rowHeight = 22, height = 3 * rowHeight + 4;

    explicit FolderList (const juce::String& whenEmpty);

    std::function<void()> onAdd, onChange;

    const std::vector<std::string>& folders() const     { return list; }
    void setFolders (std::vector<std::string>);         // reports nothing
    void add (const std::string&);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Rows final : juce::Component, juce::SettableTooltipClient
    {
        explicit Rows (FolderList& f) : owner (f) {}
        void paint (juce::Graphics&) override;
        void mouseMove (const juce::MouseEvent&) override;
        void mouseExit (const juce::MouseEvent&) override       { hovered = -1; repaint(); }
        void mouseUp (const juce::MouseEvent&) override;

        FolderList& owner;
        int hovered = -1;
    };

    std::vector<std::string> list;
    juce::String emptyText;
    Rows rows { *this };
    juce::Viewport view;
    Button addButton { "Add a folder", Icon::plus, "Add Folder", Button::Face::solid };

    void update();
};
}
