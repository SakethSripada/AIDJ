#pragma once

#include "app/TitleBar.h"
#include "ui/support/FrameClock.h"
#include "ui/theme/Theme.h"

namespace spritz::app
{
/** A window beside the main one, such as the settings. Its owner deletes it when it closes. */
class ToolWindow final : public juce::DocumentWindow
{
public:
    /** The content has the size it wants. */
    ToolWindow (const juce::String& title, std::unique_ptr<juce::Component> content, juce::Component* owner, std::function<void()> closed)
        : DocumentWindow (title, ui::color::panel, DocumentWindow::closeButton), onClose (std::move (closed))
    {
        setContentOwned (content.release(), true);
        setUsingNativeTitleBar (true);
        centreAroundComponent (owner, getWidth(), getHeight());
        setVisible (true);
        matchTitleBar (*this, ui::color::panel);
    }

    /** Later, because closing deletes this window. */
    void closeButtonPressed() override      { juce::MessageManager::callAsync ([window = SafePointer (this)] { if (window != nullptr) window->onClose(); }); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const bool closes = key == juce::KeyPress (juce::KeyPress::escapeKey) || key == juce::KeyPress ('w', juce::ModifierKeys::commandModifier, 0);
        if (! closes) return DocumentWindow::keyPressed (key);
        closeButtonPressed();
        return true;
    }

private:
    std::function<void()> onClose;
};
}
