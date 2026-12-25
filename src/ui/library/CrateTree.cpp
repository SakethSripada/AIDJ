#include "CrateTree.h"
#include "ui/support/Format.h"
#include "ui/support/Prompt.h"
#include "ui/support/TrackDrag.h"
#include "ui/theme/Icons.h"
#include "ui/theme/Surface.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
using library::Crate;

namespace { constexpr int rowHeight = size::tableRow, indent = 14, top = 6; const juce::String crateMark ("spritz-crate:"); }

CrateTree::CrateTree (Source& s) : source (s)
{
    setOpaque (true);
    setTitle ("Crates");
    update();
}

void CrateTree::update()
{
    crates = source.crates();
    std::stable_sort (crates.begin(), crates.end(), [] (auto& a, auto& b) { return a.position < b.position; });
    rows = { { { List::all }, "All tracks" }, { { List::added }, "Recently added" }, { { List::played }, "Recently played" } };
    addRows (0, 0);
    if (rowOf (choice) < 0) choose ({});
    scrollBy (0);
    repaint();
}

void CrateTree::addRows (library::CrateId parent, int depth)
{
    for (auto& c : crates)
    {
        if (c.parent != parent) continue;
        const bool isFolder = c.kind == Crate::Kind::folder;
        rows.push_back ({ { List::crate, c.id }, juce::String (c.name), depth, isFolder ? -1 : c.trackCount, isFolder, c.kind == Crate::Kind::smart });
        if (closed.count (c.id) == 0) addRows (c.id, depth + 1);
    }
}

const Crate* CrateTree::crateOf (const Row& row) const
{
    if (row.choice.list == List::crate) for (auto& c : crates) if (c.id == row.choice.crate) return &c;
    return nullptr;
}

int CrateTree::rowOf (const Choice& c) const
{
    for (int i = 0; i < (int) rows.size(); ++i) if (rows[(std::size_t) i].choice == c) return i;
    return -1;
}

juce::String CrateTree::nameOfChoice() const    { const int row = rowOf (choice); return row < 0 ? juce::String() : rows[(std::size_t) row].name; }

void CrateTree::choose (Choice c)
{
    if (choice == c) return;
    choice = c;
    repaint();
    if (onChoose) onChoose (c);
}

void CrateTree::step (int by)
{
    for (int row = rowOf (choice), left = std::abs (by); left > 0;)
    {
        row += by > 0 ? 1 : -1;
        if (row < 0 || row >= (int) rows.size()) return;
        if (rows[(std::size_t) row].isFolder) continue;
        --left;
        choose (rows[(std::size_t) row].choice);
    }
}

// A gap sets what the user made apart from what is always there.
juce::Rectangle<int> CrateTree::rowArea (int i) const   { return { 4, top + i * rowHeight + (i > 2 ? 8 : 0) - offset * rowHeight, getWidth() - 8, rowHeight }; }

int CrateTree::rowAt (int y) const
{
    for (int i = 0; i < (int) rows.size(); ++i) if (rowArea (i).getY() <= y && y < rowArea (i).getBottom()) return i;
    return -1;
}

void CrateTree::scrollBy (int by)
{
    const int shown = juce::jmax (1, (getHeight() - top - 8) / rowHeight);
    offset = juce::jlimit (0, juce::jmax (0, (int) rows.size() - shown), offset + by);
    repaint();
}

void CrateTree::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel)
{
    editor.reset();
    // Whole rows, so that none is ever cut in half. Small steps of a trackpad add up.
    wheelRest -= wheel.deltaY * 10.0f;
    const int by = (int) wheelRest;
    wheelRest -= (float) by;
    scrollBy (by);
}

void CrateTree::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    for (int i = 0; i < (int) rows.size(); ++i)
    {
        const auto& row = rows[(std::size_t) i];
        const auto area = rowArea (i);
        if (area.getY() < 0 || area.getBottom() > getHeight()) continue;
        const bool isChosen = row.choice == choice;
        if (isChosen || hovered == i) fillRounded (g, area.toFloat(), isChosen ? color::row : color::grouped, size::radiusItem);
        if (drop.row == i && drop.place == Drop::Place::inside) drawSolidRing (g, area.toFloat(), size::radiusItem);
        else if (drop.row == i)
        {
            g.setColour (color::on);
            g.fillRect (area.withTrimmedLeft (8 + row.depth * indent).withY (drop.place == Drop::Place::before ? area.getY() - 1 : area.getBottom() - 1).withHeight (2));
        }

        auto text = area.withTrimmedLeft (8 + row.depth * indent).withTrimmedRight (8);
        if (row.choice.list == List::crate)
        {
            const auto mark = text.removeFromLeft (14).toFloat();
            g.setColour (color::text3);
            if (row.isFolder)       drawIcon (g, closed.count (row.choice.crate) > 0 ? Icon::chevronRight : Icon::chevronDown, mark.withTrimmedRight (2.0f), 11.0f);
            else if (row.isSmart)   drawIcon (g, Icon::search, mark.withTrimmedRight (3.0f), 10.0f);
            else                    drawIcon (g, Icon::list, mark.withTrimmedRight (3.0f), 10.0f);
            text.removeFromLeft (2);
        }

        if (row.count >= 0)
        {
            g.setColour (color::text3);
            drawText (g, juce::String (row.count), TextStyle::small, text.removeFromRight (34), juce::Justification::centredRight);
        }
        g.setColour (isChosen ? color::text : row.isFolder ? color::text : color::text2);
        drawText (g, row.name, row.isFolder ? TextStyle::strong : TextStyle::body, text);
    }
}

//==============================================================================
void CrateTree::mouseMove (const juce::MouseEvent& e)   { if (const int row = rowAt (e.y); std::exchange (hovered, row) != row) repaint(); }

void CrateTree::mouseDown (const juce::MouseEvent& e)
{
    editor.reset();
    const int i = rowAt (e.y);
    if (e.mods.isPopupMenu()) return openMenu (i);
    if (i < 0) return;
    const auto row = rows[(std::size_t) i];
    // A folder opens when it is let go, because it may be dragged first.
    if (row.isFolder) pressedFolder = i;
    else choose (row.choice);
}

void CrateTree::mouseDrag (const juce::MouseEvent& e)
{
    const int i = rowAt (e.getMouseDownY());
    if (i < 0 || rows[(std::size_t) i].choice.list != List::crate || e.mods.isPopupMenu() || e.getDistanceFromDragStart() <= size::dragThreshold) return;
    pressedFolder = -1;
    auto* container = juce::DragAndDropContainer::findParentDragContainerFor (this);
    if (container == nullptr || container->isDragAndDropActive()) return;
    container->startDragging (juce::var (crateMark + juce::String (rows[(std::size_t) i].choice.crate)), this, juce::ScaledImage (createComponentSnapshot (rowArea (i), true, 2.0f), 2.0));
}

void CrateTree::mouseUp (const juce::MouseEvent&)
{
    const int i = std::exchange (pressedFolder, -1);
    if (i < 0 || i >= (int) rows.size()) return;
    const auto id = rows[(std::size_t) i].choice.crate;
    if (closed.erase (id) == 0) closed.insert (id);
    update();
}

void CrateTree::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = rowAt (e.y);
    if (i >= 0 && rows[(std::size_t) i].choice.list == List::crate && ! rows[(std::size_t) i].isFolder) beginNaming (rows[(std::size_t) i].choice.crate);
}

void CrateTree::createCrate (Crate::Kind kind, library::CrateId parent)
{
    Crate c;
    c.kind = kind;
    c.parent = parent;
    c.name = kind == Crate::Kind::folder ? "New folder" : "New crate";
    source.createCrate (c, [safe = SafePointer (this), kind] (library::CrateId id)
    {
        if (safe == nullptr) return;
        safe->update();
        if (kind == Crate::Kind::crate) safe->choose ({ List::crate, id });
        safe->beginNaming (id);
    });
}

void CrateTree::beginNaming (library::CrateId id)
{
    const int i = rowOf ({ List::crate, id });
    if (i < 0) return;
    const auto* crate = crateOf (rows[(std::size_t) i]);
    editor = std::make_unique<juce::TextEditor>();
    editor->setTitle ("Name of the crate");
    editor->setFont (fontFor (TextStyle::body));
    editor->setJustification (juce::Justification::centredLeft);
    editor->setIndents (5, 0);
    editor->setText (juce::String (crate->name), false);
    editor->setBounds (rowArea (i).withTrimmedLeft (16 + rows[(std::size_t) i].depth * indent).reduced (0, 1));
    addAndMakeVisible (*editor);
    editor->selectAll();
    editor->grabKeyboardFocus();

    const auto close = [safe = SafePointer (this), before = *crate] (bool shouldKeep)
    {
        if (safe == nullptr || safe->editor == nullptr) return;
        auto changed = before;
        changed.name = safe->editor->getText().trim().toStdString();
        safe->editor->onReturnKey = safe->editor->onFocusLost = safe->editor->onEscapeKey = nullptr;
        juce::MessageManager::callAsync ([safe] { if (safe) safe->editor.reset(); });
        if (! shouldKeep || changed.name.empty() || changed.name == before.name) return;
        safe->source.updateCrate (changed);
        safe->update();
    };
    editor->onReturnKey = editor->onFocusLost = [close] { close (true); };
    editor->onEscapeKey = [close] { close (false); };
}

void CrateTree::openMenu (int i)
{
    juce::PopupMenu menu;
    const auto* crate = i >= 0 ? crateOf (rows[(std::size_t) i]) : nullptr;
    const auto parent = crate == nullptr ? library::CrateId (0) : crate->kind == Crate::Kind::folder ? crate->id : crate->parent;
    const auto create = [safe = SafePointer (this), parent] (Crate::Kind kind) { return [safe, parent, kind] { if (safe) safe->createCrate (kind, parent); }; };
    menu.addItem ("New crate", create (Crate::Kind::crate));
    menu.addItem ("New folder", create (Crate::Kind::folder));
    menu.addItem ("New smart crate...", [safe = SafePointer (this), parent]
    {
        if (safe) askForText (*safe, "Tracks that match, such as energy>=8 bpm=120..126", {}, [safe, parent] (juce::String rule)
        {
            if (safe == nullptr || rule.trim().isEmpty()) return;
            Crate c;
            c.kind = Crate::Kind::smart;
            c.parent = parent;
            c.name = c.rule = rule.trim().toStdString();
            safe->source.createCrate (c, [safe] (library::CrateId id) { if (safe) { safe->update(); safe->choose ({ List::crate, id }); safe->beginNaming (id); } });
        }, 320);
    });

    if (crate != nullptr)
    {
        menu.addSeparator();
        menu.addItem ("Rename", [safe = SafePointer (this), id = crate->id] { if (safe) safe->beginNaming (id); });
        if (crate->kind == Crate::Kind::smart)
            menu.addItem ("Change what it matches...", [safe = SafePointer (this), before = *crate]
            {
                if (safe) askForText (*safe, "Tracks that match", juce::String (before.rule), [safe, before] (juce::String rule)
                {
                    if (safe == nullptr) return;
                    auto changed = before;
                    changed.rule = rule.trim().toStdString();
                    safe->source.updateCrate (changed);
                }, 320);
            });
        menu.addItem ("Delete, but keep the tracks", [safe = SafePointer (this), id = crate->id] 
        {
            if (safe == nullptr) return;
            const auto name = safe->rows[(std::size_t) juce::jmax (0, safe->rowOf ({ List::crate, id }))].name;
            safe->source.removeCrate (id);
            safe->update();
            if (safe->onChanged) safe->onChanged ("Deleted " + name);
        });
    }
    menu.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

Hint CrateTree::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    const int i = rowAt (p.y);
    if (i < 0) return { "Crates", { { "Right click", "New crate" } } };
    const auto& row = rows[(std::size_t) i];
    if (row.choice.list != List::crate) return { row.name, {} };
    if (row.isFolder) return { row.name, { { "Click", "Open or close" }, { "Right click", "New, rename, delete" } } };
    if (row.isSmart)  return { row.name + ", all tracks that match", { { "Right click", "Change what matches" } } };
    return { row.name + ", " + countText (row.count, "track", "tracks"), { { "Drop tracks", "Add them" }, { "Drag", "Move" }, { "Double click", "Rename" } } };
}

//==============================================================================
bool CrateTree::isInterestedInDragSource (const SourceDetails& d)   { return TrackDrag::read (d.description).has_value() || d.description.toString().startsWith (crateMark); }

bool CrateTree::isWithin (library::CrateId id, library::CrateId folder) const
{
    for (int steps = 0; id != 0 && steps < 100; ++steps)
    {
        if (id == folder) return true;
        const auto found = std::find_if (crates.begin(), crates.end(), [id] (auto& c) { return c.id == id; });
        id = found == crates.end() ? 0 : found->parent;
    }
    return false;
}

CrateTree::Drop CrateTree::dropAt (juce::Point<int> at, const juce::var& what) const
{
    using Place = Drop::Place;
    const int i = rowAt (at.y);
    if (i < 0 || rows[(std::size_t) i].choice.list != List::crate) return {};
    const auto& row = rows[(std::size_t) i];
    if (TrackDrag::read (what)) return row.isSmart ? Drop() : Drop { i, Place::inside };

    // The middle of a folder takes a crate in; above and below the middle it goes next to the row.
    const auto moved = what.toString().fromFirstOccurrenceOf (crateMark, false, false).getLargeIntValue();
    if (moved == 0 || isWithin (row.choice.crate, moved)) return {};
    const int y = at.y - rowArea (i).getY();
    if (row.isFolder && y > rowHeight / 4 && y < rowHeight * 3 / 4) return { i, Place::inside };
    return { i, y < rowHeight / 2 ? Place::before : Place::after };
}

void CrateTree::itemDragMove (const SourceDetails& d)
{
    if (d.localPosition.y < rowHeight) scrollBy (-1); else if (d.localPosition.y > getHeight() - rowHeight) scrollBy (1);
    if (const auto now = dropAt (d.localPosition, d.description); ! (std::exchange (drop, now) == now)) repaint();
}

void CrateTree::itemDropped (const SourceDetails& d)
{
    const auto to = dropAt (d.localPosition, d.description);
    drop = {};
    repaint();
    if (to.row < 0) return;
    const auto drag = TrackDrag::read (d.description);
    if (! drag) return move (d.description.toString().fromFirstOccurrenceOf (crateMark, false, false).getLargeIntValue(), to);

    const auto row = rows[(std::size_t) to.row];
    if (! row.isFolder)
    {
        source.addToCrate (row.choice.crate, drag->tracks);
        if (onChanged) onChanged ("Added " + countText ((int) drag->tracks.size(), "track", "tracks") + " to " + row.name);
        return;
    }

    // Folders hold no tracks, so dropping some on one makes a crate of them.
    Crate c;
    c.parent = row.choice.crate;
    c.name = "New crate";
    closed.erase (row.choice.crate);
    source.createCrate (c, [safe = SafePointer (this), tracks = drag->tracks] (library::CrateId id)
    {
        if (safe == nullptr) return;
        safe->source.addToCrate (id, tracks);
        safe->update();
        safe->beginNaming (id);
    });
}

void CrateTree::move (library::CrateId id, const Drop& to)
{
    const auto moved = std::find_if (crates.begin(), crates.end(), [id] (auto& c) { return c.id == id; });
    const auto* beside = crateOf (rows[(std::size_t) to.row]);
    if (moved == crates.end() || beside == nullptr) return;
    const bool isInside = to.place == Drop::Place::inside;
    const auto parent = isInside ? beside->id : beside->parent;

    std::vector<Crate> siblings;
    for (auto& c : crates) if (c.parent == parent && c.id != id) siblings.push_back (c);
    auto place = isInside ? siblings.end() : std::find_if (siblings.begin(), siblings.end(), [&] (auto& c) { return c.id == beside->id; });
    if (to.place == Drop::Place::after && place != siblings.end()) ++place;
    siblings.insert (place, *moved);

    for (int i = 0; i < (int) siblings.size(); ++i)
    {
        auto& c = siblings[(std::size_t) i];
        const auto before = std::find_if (crates.begin(), crates.end(), [&c] (auto& x) { return x.id == c.id; });
        if (before->position == i && before->parent == parent) continue;
        c.position = i;
        c.parent = parent;
        source.updateCrate (c);
    }
    if (isInside) closed.erase (parent);
    update();
}
}
