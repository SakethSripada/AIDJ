#pragma once

#include "app/ModelStore.h"
#include "app/Store.h"
#include "app/clients/Clients.h"
#include "control/SessionHost.h"
#include "control/Tools.h"
#include "devices/SoundCard.h"
#include "devices/StaysAwake.h"
#include "mcp/Server.h"
#include "midi/BoothDesk.h"
#include "midi/ports/Ports.h"
#include "ui/live/LiveSource.h"

namespace spritz::app
{
/** Everything that runs behind the window: the session, the sound card, controllers, and the door for agents. */
class Program final : private juce::Timer
{
public:
    static Result<std::unique_ptr<Program>> start (Store&);
    ~Program() override;

    /** What controllers do in the window. Message thread. */
    struct Window
    {
        std::function<void (int deck)> load;
        std::function<void (int rows)> browse, browseLists;
        std::function<void()> open;
    };
    void setWindow (Window w)                   { window = std::move (w); }

    /** Opens the card, the ports and the door, once somebody can see what becomes of it. */
    void connect();

    bool isPlaying() const;                     // anything can be heard
    /** The music fades over a second. `done` comes when it is silent, and the recording is complete. */
    void fadeOut (std::function<void()> done);

    /** The set stood when the program ended the last time, and nobody has decided yet what becomes of it. */
    bool isInterrupted() const;
    void goOn();                                // with that set
    void endSet();

    std::string connectionProblem() const       { return serverProblem; }
    devices::CardSettings cardSettings() const  { return store.card(); }
    void setCard (const devices::CardSettings&);
    void setRecording (const ui::RecordingChoice&);
    void setPlaying (const booth::Settings&);

    Store& store;
    const std::shared_ptr<session::Session> session;
    ui::LiveSource source;
    devices::SoundCard card { source };
    ModelStore models;
    Clients clients;
    midi::Controllers& controllers()            { return allControllers; }
    midi::Ports* ports()                        { return midiPorts.get(); }

private:
    Program (Store&, std::shared_ptr<session::Session>);

    Window window;
    midi::BoothDesk desk;
    midi::Controllers allControllers;
    std::unique_ptr<midi::Ports> midiPorts;

    // The server is gone before the tools, and they before the session.
    control::SessionHost host;
    control::Tools tools;
    std::unique_ptr<mcp::Server> server;
    std::string serverProblem;

    devices::StaysAwake awake;
    session::Mode lastMode = session::Mode::idle;
    bool wasInterrupted = false, wasPlaying = false;
    ui::Errands acts;
    std::function<void()> whenSilent;

    midi::BoothDesk::Rest deskRest();
    void timerCallback() override;

    /** The mixer stands the next time as somebody has left it: levels, curve, sides and headphones. */
    void restoreMixer();
    void keepMixer();
};
}
