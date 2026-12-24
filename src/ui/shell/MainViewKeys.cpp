#include "MainView.h"

// The keys of the window. Those that are held, such as Cue, need to know when they are let go.
namespace aidj::ui
{
void MainView::press (int deck, booth::Button button, int argument, bool isDown)
{
    if (isDown) source.press (deck, button, argument); else source.release (deck, button, argument);
}

bool MainView::keyPressed (const juce::KeyPress& key)
{
    const auto* shortcut = findShortcut (key);
    if (shortcut == nullptr) return false;

    // Keys that are held down repeat, which would set off a cue or a pad again and again.
    for (auto& h : heldKeys) if (h.code == key.getKeyCode()) return true;
    if (shortcut->isHeld) heldKeys.push_back ({ key.getKeyCode(), *shortcut, focused });
    return perform (*shortcut);
}

bool MainView::perform (const Shortcut& s)
{
    using booth::Button;
    const auto tap = [this] (Button b) { press (focused, b, 0, true); press (focused, b, 0, false); return true; };
    auto& table = libraryView.table();
    const int page = juce::jmax (1, table.getHeight() / size::tableRow - 2);

    switch (s.action)
    {
        case Action::play:          return tap (Button::play);
        case Action::sync:          return tap (Button::sync);
        case Action::loop:          return tap (Button::loop);
        case Action::loopHalve:     return tap (Button::loopHalve);
        case Action::loopDouble:    return tap (Button::loopDouble);
        case Action::cue:           press (focused, Button::cue, 0, true); return true;
        case Action::nudgeBack:     press (focused, Button::nudgeBack, 0, true); return true;
        case Action::nudgeForward:  press (focused, Button::nudgeForward, 0, true); return true;
        case Action::pad:           deckViews[(std::size_t) focused]->padGrid().press (s.argument); return true;
        case Action::focusDeck:     setFocusedDeck (s.argument); return true;

        case Action::loadLeft:
        case Action::loadRight:
        {
            const auto chosen = table.selected();
            const int side = s.action == Action::loadLeft ? 0 : 1;
            if (chosen.empty()) say ("Choose a track first");
            else loadTo (wishes.hasFourDecks && focused % 2 == side ? focused : slots[(std::size_t) side], chosen.front());
            return true;
        }

        case Action::rowUp:         table.moveSelection (-1, false); return true;
        case Action::rowDown:       table.moveSelection (1, false); return true;
        case Action::extendUp:      table.moveSelection (-1, true); return true;
        case Action::extendDown:    table.moveSelection (1, true); return true;
        case Action::pageUp:        table.moveSelection (-page, false); return true;
        case Action::pageDown:      table.moveSelection (page, false); return true;
        case Action::selectAll:     table.selectAll(); return true;
        case Action::search:        libraryView.focusSearch(); return true;
        case Action::rename:        table.rename (table.focusedRow(), ColumnId::title); return true;
        case Action::removeRows:    libraryView.removeSelected(); return true;

        case Action::bigLibrary:    setLibraryBig (! isLibraryBig()); return true;
        case Action::fourDecks:     setFourDecks (! hasFourDecks()); return true;
        case Action::zoomIn:        waveZone.zoomBy (std::sqrt (2.0)); return true;
        case Action::zoomOut:       waveZone.zoomBy (std::sqrt (0.5)); return true;
        case Action::handOver:      topBar.agent().hand(); return true;
        case Action::undo:          source.undo(); return true;
        case Action::record:        source.record (moves.state() == nullptr || ! moves.state()->isRecording); return true;

        case Action::cancel:
            if (isDragAndDropActive() || ValueControl::cancelDrag()) return true;
            source.stopPreview();
            if (isLibraryBig()) setLibraryBig (false); else waveZone.lookAtNow();
            return true;
    }
    return false;
}

void MainView::releaseKeys (const std::function<bool (const HeldKey&)>& isReleased)
{
    using booth::Button;
    std::vector<HeldKey> released;
    for (auto& h : heldKeys) if (isReleased (h)) released.push_back (h);
    std::erase_if (heldKeys, isReleased);

    for (auto& h : released)
        switch (h.shortcut.action)
        {
            case Action::cue:           press (h.deck, Button::cue, 0, false); break;
            case Action::nudgeBack:     press (h.deck, Button::nudgeBack, 0, false); break;
            case Action::nudgeForward:  press (h.deck, Button::nudgeForward, 0, false); break;
            case Action::pad:           deckViews[(std::size_t) h.deck]->padGrid().release (h.shortcut.argument); break;
            default:                    break;
        }
}

bool MainView::keyStateChanged (bool isDown)
{
    if (! isDown) releaseKeys ([this] (auto& h) { return ! host.isKeyDown (h.code); });
    return false;
}

// Whatever takes the keyboard also takes the news of keys that are let go.
void MainView::focusLost (FocusChangeType)      { releaseKeys ([] (auto&) { return true; }); }
}
