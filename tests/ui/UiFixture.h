#pragma once

#include "ui/demo/DemoSource.h"
#include "ui/shell/MainView.h"
#include "ui/theme/LookAndFeel.h"

namespace spritz::test
{
/** The whole window on a made-up set, without a screen. Mouse events are given to components directly and
    frames are run by hand. Nothing glides, unless a test asks for it. */
struct UiFixture
{
    explicit UiFixture (ui::DemoSource::Scene scene = ui::DemoSource::Scene::beforeMix, juce::Rectangle<int> size = { 1440, 900 })
        : source (scene)
    {
        juce::LookAndFeel::setDefaultLookAndFeel (&lookAndFeel);
        ui::motion::isReduced = true;
        source.setRunning (false);

        ui::MainView::Host host;
        host.isKeyDown = [this] (int code) { return std::find (keysDown.begin(), keysDown.end(), code) != keysDown.end(); };
        host.act = [this] (auto) { ++acts; };
        host.saveFile = [] (auto&, auto& name, auto&, auto chosen) { chosen (("/tmp/" + name).toStdString()); };
        view = std::make_unique<ui::MainView> (source, std::move (host));
        view->setSize (size.getWidth(), size.getHeight());
        frame();
        source.takeCalls();
    }

    ~UiFixture()
    {
        view.reset();
        juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
    }

    static juce::MouseEvent event (juce::Component& c, juce::Point<int> at, juce::Point<int> downAt, int modifiers = juce::ModifierKeys::leftButtonModifier, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), juce::ModifierKeys (modifiers), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 &c, &c, now, downAt.toFloat(), now, clicks, at != downAt };
    }

    /** One refresh of the screen, long enough after the last that slow text is brought up to date too. */
    void frame (double length = 0.11)
    {
        juce::SharedResourcePointer<ui::FrameClock> clock;
        clock->tick (time += length);
    }

    static void click (juce::Component& c, juce::Point<int> at, int modifiers = juce::ModifierKeys::leftButtonModifier)
    {
        c.mouseDown (event (c, at, at, modifiers));
        c.mouseUp (event (c, at, at, modifiers));
    }
    static void click (juce::Component& c)      { click (c, c.getLocalBounds().getCentre()); }

    static void drag (juce::Component& c, juce::Point<int> from, juce::Point<int> to, int modifiers = juce::ModifierKeys::leftButtonModifier, bool shouldRelease = true)
    {
        c.mouseDown (event (c, from, from, modifiers));
        for (int i = 1; i <= 8; ++i) c.mouseDrag (event (c, from + (to - from) * i / 8, from, modifiers));
        if (shouldRelease) c.mouseUp (event (c, to, from, modifiers));
    }

    void keyDown (const juce::KeyPress& k)      { keysDown.push_back (k.getKeyCode()); view->keyPressed (k); }
    void keyUp (const juce::KeyPress& k)        { std::erase (keysDown, k.getKeyCode()); view->keyStateChanged (false); }

    /** The first component of a type inside another that `isIt` accepts. */
    template <class Type, class Test>
    static Type* find (juce::Component& parent, Test&& isIt)
    {
        for (auto* child : parent.getChildren())
        {
            if (auto* found = dynamic_cast<Type*> (child); found != nullptr && isIt (*found)) return found;
            if (auto* found = find<Type> (*child, isIt)) return found;
        }
        return nullptr;
    }

    template <class Type>
    static Type* named (juce::Component& parent, const juce::String& title)     { return find<Type> (parent, [&] (Type& c) { return c.getTitle() == title || c.getName() == title; }); }

    ui::LookAndFeel lookAndFeel;
    ui::DemoSource source;
    std::unique_ptr<ui::MainView> view;
    std::vector<int> keysDown;
    int acts = 0;                               // what the menus asked of the program
    double time = 1000.0;
};
}
