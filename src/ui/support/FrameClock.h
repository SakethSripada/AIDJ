#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace spritz::ui
{
/** Calls everything in the program that moves on its own, once per screen refresh.

    There is one, which every window keeps going. It ticks with the first window that is drawn, so
    nothing stops when the main window is minimized while the window of a device is open.

    Clients compare with what they last drew and repaint only what differs, so a stopped
    transport costs nothing. No view has a timer. */
class FrameClock
{
public:
    struct Client
    {
        virtual ~Client() = default;
        virtual void frame (double seconds) = 0;
    };

    /** Kept by a window for as long as it is open. */
    class Window
    {
    public:
        explicit Window (juce::Component& c) : vblank (&c, [this] (double seconds) { clock->refreshed (*this, seconds); }) {}
        ~Window()                   { clock->closed (*this); }

        FrameClock& frames()        { return *clock; }

    private:
        juce::SharedResourcePointer<FrameClock> clock;
        juce::VBlankAttachment vblank;

        JUCE_DECLARE_NON_COPYABLE (Window)
    };

    void add (Client& c)            { clients.add (&c); }
    void remove (Client& c)         { clients.remove (&c); }

    /** A window was refreshed. Only one of them moves the clock on: the one that did last time,
        or the next that comes after that one has been silent for a few frames. */
    void refreshed (const Window& w, double seconds)
    {
        if (leader != &w && leader != nullptr && std::abs (seconds - last) < patience) return;
        leader = &w;
        tick (seconds);
    }

    /** Public so that tests and benchmarks can run frames without a screen. */
    void tick (double seconds)
    {
        last = seconds;
        clients.call ([=] (Client& c) { c.frame (seconds); });
    }

private:
    static constexpr double patience = 0.1;

    juce::ListenerList<Client> clients;
    const Window* leader = nullptr;
    double last = 0.0;

    void closed (const Window& w)   { if (leader == &w) leader = nullptr; }
};
}
