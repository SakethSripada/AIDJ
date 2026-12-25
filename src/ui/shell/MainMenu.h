#pragma once

#include "ui/shell/MainView.h"

namespace spritz::ui
{
/** The menus of the window. On macOS they are in the bar at the top of the screen, and everywhere behind the button in
    the top bar. Whatever has a key says so. */
juce::StringArray menuNames();
juce::PopupMenu menuNamed (const juce::String&, MainView&, Source&, const MainView::Host&);

/** All of them in one, for the button. */
juce::PopupMenu allMenus (MainView&, Source&, const MainView::Host&);
}
