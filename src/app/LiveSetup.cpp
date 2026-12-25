#include "LiveSetup.h"
#include "ui/setup/Page.h"
#include "ui/support/Format.h"

namespace spritz::app
{
namespace
{
const session::Actor person;

juce::File fileOf (const std::string& path)     { return juce::File::isAbsolutePath (ui::text (path)) ? juce::File (ui::text (path)) : juce::File(); }
juce::File musicFolder()                        { return juce::File::getSpecialLocation (juce::File::userMusicDirectory); }
double now()                                    { return juce::Time::getMillisecondCounterHiRes() * 0.001; }

template <class Slow>
bool isDue (Slow& s, double every)
{
    if (now() - s.askedAt < every) return false;
    s.askedAt = now();
    return true;
}
}

LiveSetup::LiveSetup (Program& p) : program (p)
{
    if (const auto serato = musicFolder().getChildFile ("_Serato_"); serato.isDirectory()) foundSerato = serato.getFullPathName().toStdString();
}

//==============================================================================
ui::ImportState LiveSetup::importState (Import kind) const
{
    ui::ImportState s;
    if (kind == Import::serato && ! foundSerato.empty()) s.note = "Found in " + musicFolder().getFileName().toStdString();

    const auto running = imports.find (kind);
    if (running == imports.end()) return s;
    for (auto& job : program.session->state()->jobs)
    {
        if (job.id != running->second.job) continue;
        s.isRunning = ! job.isDone;
        s.progress = job.progress;
        s.isProblem = ! job.problem.empty();
        const int added = trackCount() - running->second.before;
        s.note = s.isProblem ? job.problem : s.isRunning ? "Reading" : added > 0 ? "Added " + ui::countText (added, "track", "tracks").toStdString() : "Nothing in it was new";
    }
    return s;
}

void LiveSetup::import (Import kind)
{
    const auto chosen = [this, kind] (const juce::File& f) { begin (kind, f); };
    switch (kind)
    {
        case Import::folder:        return dialog.chooseFolder ("Add a folder of music", musicFolder(), chosen);
        case Import::rekordbox:     return dialog.open ("Open the XML file from rekordbox", musicFolder(), "*.xml", chosen);
        case Import::playlist:      return dialog.open ("Open a playlist", musicFolder(), "*.m3u;*.m3u8", chosen);
        case Import::serato:
            if (! foundSerato.empty()) return begin (kind, fileOf (foundSerato));
            return dialog.chooseFolder ("Choose the folder _Serato_", musicFolder(), chosen);
    }
}

void LiveSetup::begin (Import kind, const juce::File& f)
{
    auto file = f;
    if (kind == Import::serato && file.getFileName() != "_Serato_") file = file.getChildFile ("_Serato_");
    if (kind == Import::serato && ! file.isDirectory())
    {
        if (onProblem) onProblem ("There is no folder _Serato_ in " + f.getFileName().toStdString());
        return;
    }
    const int before = trackCount();
    errands.run ([this, path = file.getFullPathName().toStdString()] { return program.session->import ({ path }, person); },
                 [this, kind, before] (int job) { imports[kind] = { job, before }; });
}

//==============================================================================
std::vector<ui::ClientInfo> LiveSetup::clients() const
{
    if (isDue (knownClients, 2.0)) errands.run ([this] { return program.clients.list(); }, [this] (std::vector<ui::ClientInfo> list) { knownClients.value = std::move (list); });
    auto list = knownClients.value;
    for (auto& c : list) if (const auto p = clientProblems.find (c.id); p != clientProblems.end()) c.note = p->second;
    return list;
}

void LiveSetup::changeClient (const std::string& id, bool isConnected)
{
    clientProblems[id] = isConnected ? "Connecting" : "Disconnecting";
    errands.run ([this, id, isConnected] { return std::pair (isConnected ? program.clients.connect (id) : program.clients.disconnect (id), program.clients.list()); },
                 [this, id] (std::pair<Status, std::vector<ui::ClientInfo>> done)
                 {
                     clientProblems.erase (id);
                     if (! done.first) clientProblems[id] = done.first.error().message;
                     knownClients.value = std::move (done.second);
                 });
}

void LiveSetup::setPermission (std::uint64_t connection, session::Permission p)
{
    for (auto& a : agents()) if (a.connection == connection) program.store.noteAsked (a);
    errands.run ([this, connection, p] { program.session->setPermission (connection, p); });
}

void LiveSetup::setOpenFolders (const std::vector<std::string>& folders)
{
    errands.run ([this, folders] { program.session->setOpenFolders (folders); });
}

void LiveSetup::chooseFolder (std::function<void (std::string)> chosen)
{
    dialog.chooseFolder ("Choose a folder", musicFolder(), [chosen = std::move (chosen)] (const juce::File& f) { chosen (f.getFullPathName().toStdString()); });
}

void LiveSetup::chooseSound (std::function<void (std::string)> chosen)
{
    dialog.open ("Choose a sound", musicFolder(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.ogg;*.m4a", [chosen = std::move (chosen)] (const juce::File& f) { chosen (f.getFullPathName().toStdString()); });
}

void LiveSetup::saveFile (const std::string& title, const std::string& name, const std::string& kinds, std::function<void (std::string)> chosen)
{
    dialog.save (ui::text (title), musicFolder().getChildFile (ui::text (name)), ui::text (kinds), [chosen = std::move (chosen), ending = juce::File (musicFolder().getChildFile (ui::text (name))).getFileExtension()] (const juce::File& f)
    {
        // The ending says what kind of file it becomes.
        chosen ((f.getFileExtension().isEmpty() ? f.withFileExtension (ending) : f).getFullPathName().toStdString());
    });
}

//==============================================================================
std::int64_t LiveSetup::bytesFree() const
{
    auto folder = fileOf (recording().folder);
    while (folder != juce::File() && ! folder.exists() && folder != folder.getParentDirectory()) folder = folder.getParentDirectory();
    const auto bytes = folder.getBytesFreeOnVolume();
    return bytes > 0 ? bytes : -1;
}

std::int64_t LiveSetup::stemBytes() const
{
    if (isDue (cacheBytes, 5.0)) errands.run ([this] { return program.session->cache().bytes(); }, [this] (std::int64_t b) { cacheBytes.value = b; });
    return cacheBytes.value;
}

void LiveSetup::forgetStems()
{
    errands.run ([this] { program.session->cache().trimTo (0); return program.session->cache().bytes(); }, [this] (std::int64_t b) { cacheBytes.value = b; });
}

std::string LiveSetup::version() const          { return SPRITZ_APP_VERSION; }

void LiveSetup::open (Place place)
{
    const juce::String repository = "https://github.com/SakethSripada/SpritzDJ";
    switch (place)
    {
        case Place::source:     juce::URL (repository).launchInDefaultBrowser(); break;
        case Place::license:    juce::URL (repository + "/blob/main/LICENSE").launchInDefaultBrowser(); break;
        case Place::credits:    juce::URL (repository + "/blob/main/docs/credits.md").launchInDefaultBrowser(); break;
        case Place::files:      program.store.folder().revealToUser(); break;
        case Place::manual:     juce::URL (repository + "/blob/main/docs/decks.md").launchInDefaultBrowser(); break;
        case Place::agentGuide: juce::URL (repository + "/blob/main/docs/agents.md").launchInDefaultBrowser(); break;
        case Place::problems:   juce::URL (repository + "/issues").launchInDefaultBrowser(); break;
        case Place::recordings:
        {
            // It is made by the first recording.
            const auto folder = fileOf (recording().folder);
            folder.createDirectory();
            folder.startAsProcess();
            break;
        }
    }
}
}
