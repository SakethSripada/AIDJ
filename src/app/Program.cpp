#include "Program.h"
#include "ui/setup/Page.h"

namespace spritz::app
{
namespace
{
std::string pathOf (const juce::File& f)        { return f.getFullPathName().toStdString(); }

/** Files that come with the program: inside the application on macOS, beside it elsewhere. */
juce::File resources()
{
    const auto program = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
   #if JUCE_MAC
    return program.getSiblingFile ("Resources");
   #else
    return program;
   #endif
}

juce::File bridge()
{
   #if JUCE_WINDOWS
    const auto name = "spritz-dj-mcp.exe";
   #else
    const auto name = "spritz-dj-mcp";
   #endif
    return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getSiblingFile (name);
}

/** Those that came with the program and aren't in the folder yet, which is where the others are downloaded to. */
void copyModels (const juce::File& from, const juce::File& to)
{
    if (! from.isDirectory()) return;
    to.createDirectory();
    for (auto& f : from.findChildFiles (juce::File::findFiles, false, "*.onnx"))
        if (const auto target = to.getChildFile (f.getFileName()); target.getSize() != f.getSize()) f.copyFileTo (target);
}

const session::Actor person;
}

Result<std::unique_ptr<Program>> Program::start (Store& store)
{
    copyModels (resources().getChildFile ("Models"), store.file ("Models"));

    session::Options options;
    options.libraryFile = pathOf (store.file ("Library.db"));
    options.cacheFolder = pathOf (store.file ("Cache"));
    options.modelFolder = pathOf (store.file ("Models"));
    options.sampleFolder = pathOf (resources().getChildFile ("Samples"));
    options.recordingFolder = store.recording().folder;
    auto session = session::Session::create (std::move (options));
    if (! session) return session.error();
    return std::unique_ptr<Program> (new Program (store, std::move (*session)));
}

Program::Program (Store& s, std::shared_ptr<session::Session> running)
    : store (s), session (std::move (running)), source (session), models (pathOf (s.file ("Models"))),
      clients (Clients::Places::ofThisComputer (toPath (pathOf (bridge())))),
      desk (session->booth(), session->engine(), deskRest()), allControllers (desk, pathOf (s.file ("Controllers"))),
      host (session), tools (host, pathOf (s.file ("agents.json")))
{
    lastMode = session->state()->mode;
    wasInterrupted = lastMode == session::Mode::paused;
    setRecording (store.recording());

    source.audioStatus = [this]
    {
        const auto status = card.status();
        const bool isOpen = status.state == devices::CardStatus::State::running || status.state == devices::CardStatus::State::waiting;
        const bool hasHeadphones = status.hasCue || (! status.headphones.empty() && status.headphonesProblem.empty());
        return ui::Source::AudioStatus { isOpen ? status.rate : 0.0, status.latency * 1000.0, status.buffer, hasHeadphones };
    };
}

Program::~Program()
{
    stopTimer();
    server.reset();
    midiPorts.reset();
    card.close();
}

midi::BoothDesk::Rest Program::deskRest()
{
    // The ports have threads of their own, and the window may be busy or gone.
    const auto post = [this] (std::function<void()> what) { acts.later (std::move (what)); };
    midi::BoothDesk::Rest rest;
    rest.load = [this, post] (int deck) { post ([this, deck] { if (window.load) window.load (deck); }); };
    rest.browse = [this, post] (int rows) { post ([this, rows] { if (window.browse) window.browse (rows); }); };
    rest.open = [this, post] { post ([this] { if (window.open) window.open(); }); };
    return rest;
}

void Program::connect()
{
    (void) card.open (store.card());            // what is wrong is shown from its status
    midiPorts = std::make_unique<midi::Ports> (allControllers);
    server = std::make_unique<mcp::Server> (tools);
    if (const auto status = server->start(); ! status) serverProblem = status.error().message;
    startTimerHz (4);
}

void Program::setCard (const devices::CardSettings& s)
{
    store.setCard (s);
    (void) card.open (s);
}

void Program::setRecording (const ui::RecordingChoice& r)
{
    store.setRecording (r);
    session->setRecording (r.folder, r.isFlac);
}

//==============================================================================
bool Program::isPlaying() const
{
    if (card.status().state != devices::CardStatus::State::running) return false;
    const auto s = session->engine().snapshot();
    if (s.isPaused) return false;
    return std::any_of (s.decks.begin(), s.decks.end(), [] (auto& d) { return d.isPlaying; });
}

void Program::fadeOut (std::function<void()> done)
{
    source.fadeOut();
    whenSilent = [this, done = std::move (done)]
    {
        acts.run ([this] { return session->state()->isRecording ? session->record (false, person) : Status (Ok {}); }, [done] (const Status&) { done(); });
    };
    startTimerHz (20);
}

bool Program::isInterrupted() const             { return wasInterrupted; }

void Program::goOn()
{
    wasInterrupted = false;
    card.resume();
    acts.run ([this] { (void) session->pause (false, person); });
}

void Program::endSet()
{
    wasInterrupted = false;
    acts.run ([this] { (void) session->stop (person); });
}

void Program::timerCallback()
{
    // Without a card nobody hears the fade, and it would never end.
    if (whenSilent && (source.isSilent() || card.status().state != devices::CardStatus::State::running)) std::exchange (whenSilent, {})();

    const auto state = session->state();
    const bool isRunning = card.status().state == devices::CardStatus::State::running;
    const bool plays = isPlaying();
    awake.update (plays || state->isRecording, juce::Time::getMillisecondCounterHiRes() * 0.001);

    if (state->mode != session::Mode::paused) wasInterrupted = false;

    // Nothing starts by itself after a long interruption, unless there is nothing that could.
    if (card.status().state == devices::CardStatus::State::waiting && ! wasPlaying) card.resume();
    if (isRunning) wasPlaying = plays;

    if (std::exchange (lastMode, state->mode) == session::Mode::idle && state->mode == session::Mode::playing && store.recording().startsWithSet && ! state->isRecording)
        acts.run ([this] { (void) session->record (true, person); });
}
}
