#pragma once

#include "ui/Source.h"
#include "ui/support/Hint.h"
#include <set>

namespace aidj::ui
{
/** Where tracks can be looked for: everything, what is new, and the user's folders and crates. */
class CrateTree final : public juce::Component, public HintSource, public juce::DragAndDropTarget
{
public:
    explicit CrateTree (Source&);

    /** What a row shows: a crate, or one of the lists that every library has. */
    enum class List { all, added, played, crate };
    struct Choice
    {
        List list = List::all;
        library::CrateId crate = 0;
        bool operator== (const Choice&) const = default;
    };

    std::function<void (Choice)> onChoose;
    const Choice& chosen() const                { return choice; }
    juce::String nameOfChoice() const;
    void choose (Choice);
    void update();                              // after a change of the library

    void beginNaming (library::CrateId);
    void createCrate (library::Crate::Kind, library::CrateId parent);

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override   { hovered = -1; repaint(); }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void resized() override                     { scrollBy (0); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override   { dropRow = -1; repaint(); }
    void itemDropped (const SourceDetails&) override;

    juce::Rectangle<int> rowArea (int) const;
    int rowOf (const Choice&) const;

private:
    struct Row { Choice choice; juce::String name; int depth = 0, count = -1; bool isFolder = false, isSmart = false; };

    Source& source;
    std::vector<Row> rows;
    std::set<library::CrateId> closed;
    Choice choice;
    int hovered = -1, dropRow = -1, offset = 0;
    std::unique_ptr<juce::TextEditor> editor;

    int rowAt (int y) const;
    const library::Crate* crateOf (const Row&) const;
    std::vector<library::Crate> crates;
    void addRows (library::CrateId parent, int depth);
    void openMenu (int row);
    void scrollBy (int pixels);
};
}
