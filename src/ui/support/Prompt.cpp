#include "Prompt.h"
#include "ui/theme/Text.h"

namespace spritz::ui
{
namespace
{
class Prompt final : public juce::Component
{
public:
    Prompt (juce::String t, const juce::String& current, std::function<void (juce::String)> d, int width) : title (std::move (t)), done (std::move (d))
    {
        editor.setFont (fontFor (TextStyle::body));
        editor.setJustification (juce::Justification::centredLeft);
        editor.setText (current, false);
        editor.onReturnKey = [this]
        {
            const auto text = editor.getText().trim();
            if (text.isNotEmpty() && done) done (text);
            close();
        };
        editor.onEscapeKey = [this] { close(); };
        addAndMakeVisible (editor);
        setSize (width, 56);
    }

    void visibilityChanged() override       { editor.selectAll(); editor.grabKeyboardFocus(); }
    void parentHierarchyChanged() override  { editor.grabKeyboardFocus(); }
    void resized() override                 { editor.setBounds (getLocalBounds().reduced (6).removeFromBottom (22)); }

    void paint (juce::Graphics& g) override
    {
        g.setColour (color::text2);
        drawText (g, title, TextStyle::body, getLocalBounds().reduced (8, 6).withHeight (16));
    }

private:
    juce::String title;
    std::function<void (juce::String)> done;
    juce::TextEditor editor;

    void close()    { if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss(); }
};
}

void askForText (juce::Component& owner, const juce::String& title, const juce::String& current, std::function<void (juce::String)> done, int width)
{
    const auto pointer = juce::Desktop::getMousePosition();
    const auto area = owner.getScreenBounds().contains (pointer) ? juce::Rectangle<int> (pointer, pointer).expanded (2) : owner.getScreenBounds().withSizeKeepingCentre (4, 4);
    auto* window = owner.getTopLevelComponent();
    juce::CallOutBox::launchAsynchronously (std::make_unique<Prompt> (title, current, std::move (done), width), window->getLocalArea (nullptr, area), window);
}
}
