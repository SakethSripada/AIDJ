#include "AgentsPage.h"
#include "ui/setup/PermissionText.h"

namespace spritz::ui
{
void ConnectedAgents::setAgents (std::vector<session::AgentInfo> list)
{
    const auto isSame = list.size() == agents.size() && std::equal (list.begin(), list.end(), agents.begin(), [] (auto& a, auto& b)
                        { return a.connection == b.connection && a.permission == b.permission && a.name == b.name && a.client == b.client && a.doing == b.doing; });
    if (isSame) return;
    agents = std::move (list);
    choices.clear();
    for (auto& a : agents)
    {
        std::vector<Segmented::Option> options;
        for (auto& p : permissionTexts) options.push_back ({ Icon::none, p.name, p.meaning, {} });
        choices.push_back (std::make_unique<Segmented> ("What " + text (a.name) + " may do", std::move (options)));
        choices.back()->setSelected ((int) a.permission);
        choices.back()->onChange = [this, id = a.connection] (int i) { if (onChange) onChange (id, permissionTexts[(std::size_t) i].permission); };
        addAndMakeVisible (*choices.back());
    }
    resized();
    repaint();
}

void ConnectedAgents::resized()
{
    for (int i = 0; auto& c : choices)
    {
        const int width = c->idealWidth();
        c->setBounds (getWidth() - 10 - width, i++ * rowHeight + 9, width, size::controlHeight);
    }
}

void ConnectedAgents::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl, color::canvas);
    for (int i = 0; auto& a : agents)
    {
        auto area = getLocalBounds().withHeight (rowHeight - 1).withY (i * rowHeight);
        if (i > 0)
        {
            g.setColour (color::line);
            g.fillRect (area.withHeight (1).translated (0, -1).reduced (1, 0));
        }
        area = area.withRight (choices[(std::size_t) i]->getX() - 10).withTrimmedLeft (12);
        drawDot (g, { (float) area.removeFromLeft (14).getX() + 4.0f, (float) area.getY() + 13.0f }, 7.0f, color::agent);
        g.setColour (color::text);
        drawText (g, text (a.name), TextStyle::strong, area.withHeight (18).translated (0, 4));
        g.setColour (color::text3);
        drawText (g, a.doing.empty() ? text (a.client) : text (a.doing), TextStyle::label, area.withHeight (15).translated (0, 21));
        ++i;
    }
}

//==============================================================================
AgentsPage::AgentsPage (SetupHost& h) : SetupPage (h)
{
    addAndMakeVisible (view);
    view.setViewedComponent (&content, false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (8);
    for (auto* c : std::initializer_list<juce::Component*> { &clients, &connected, &folders }) content.addAndMakeVisible (c);

    clients.onAction = [this] (const std::string& id)
    {
        const auto found = std::find_if (known.begin(), known.end(), [&] (auto& c) { return c.id == id; });
        if (found == known.end()) return;
        if (! found->canConnect)                                    copyCommand (id);
        else if (found->state == ClientInfo::State::connected)      host.disconnectClient (id);
        else                                                        host.connectClient (id);
        refresh();
    };
    clients.onSecond = [this] (const std::string& id) { copyCommand (id); };
    connected.onChange = [this] (std::uint64_t id, session::Permission p) { host.setPermission (id, p); };
    folders.onChange = [this] { host.setOpenFolders (folders.folders()); };
    folders.onAdd = [this] { host.chooseFolder ([page = SafePointer (this)] (std::string f) { if (page != nullptr) page->folders.add (f); }); };
}

void AgentsPage::copyCommand (const std::string& id)
{
    for (auto& c : known) if (c.id == id) juce::SystemClipboard::copyTextToClipboard (text (c.command));
}

void AgentsPage::refresh()
{
    using State = ClientInfo::State;
    using Mark = ActionList::Row::Mark;
    known = host.clients();

    std::vector<ActionList::Row> rows;
    for (auto& c : known)
    {
        ActionList::Row row;
        row.id = c.id;
        row.title = text (c.name);
        row.note = ! c.note.empty()                 ? text (c.note)
                 : c.state == State::connected      ? "Connected. Restart it once if it doesn't see Spritz DJ"
                 : c.state == State::outdated       ? "Connected to a copy of Spritz DJ in another place"
                 : c.state == State::ready          ? "Not connected"
                                                    : "Not found on this computer";
        row.action = ! c.canConnect ? "Copy" : c.state == State::connected ? "Disconnect" : c.state == State::outdated ? "Connect Again" : "Connect";
        row.second = c.canConnect && c.state != State::connected && ! c.command.empty() ? "Copy" : "";
        row.isEnabled = c.state != State::absent || ! c.canConnect;
        row.mark = c.state == State::connected ? Mark::on : c.state == State::outdated ? Mark::warning : Mark::none;
        rows.push_back (std::move (row));
    }
    clients.setRows (std::move (rows));

    const auto agents = host.agents();
    connected.setAgents (agents);
    connected.setVisible (! agents.empty());
    const auto problem = host.connectionProblem();
    const auto note = ! problem.empty() ? "Agents can't connect: " + text (problem) : agents.empty() ? juce::String ("Nobody. An agent comes in when its program starts") : juce::String();
    if (std::exchange (connectedNote, note) != note) content.repaint();
    isConnectedWarning = ! problem.empty();
    folders.setFolders (host.openFolders());
    resized();
}

void AgentsPage::resized()
{
    view.setBounds (getLocalBounds());
    const int width = getWidth() - 10;
    int y = 28;
    clients.setBounds (0, y, width, clients.idealHeight());
    y += clients.idealHeight() + 18;
    if (std::exchange (connectedY, y) != y) content.repaint();
    y += 28;
    connected.setBounds (0, y, width, connected.idealHeight());
    y += (connected.isVisible() ? connected.idealHeight() : 16) + 18;
    if (std::exchange (foldersY, y) != y) content.repaint();
    y += 28;
    folders.setBounds (0, y, width, FolderList::height);
    content.setSize (width, y + FolderList::height);
}

void AgentsPage::Content::paint (juce::Graphics& g)
{
    const auto heading = [&] (const juce::String& name, const juce::String& more, int y)
    {
        auto area = juce::Rectangle<int> (0, y, getWidth(), 20);
        g.setColour (color::text);
        drawText (g, name, TextStyle::strong, area.removeFromLeft (juce::roundToInt (textWidth (name, TextStyle::strong)) + 10));
        g.setColour (color::text3);
        drawText (g, more, TextStyle::label, area);
    };
    heading ("Programs", "Copy gives you the same as a command, to do it by hand", 0);
    heading ("Connected now", {}, page.connectedY);
    heading ("Open folders", "Agents may add music from these, and export sets into them", page.foldersY);

    g.setColour (page.isConnectedWarning ? color::warning : color::text3);
    if (page.connectedNote.isNotEmpty()) drawText (g, page.connectedNote, TextStyle::body, { 0, page.connectedY + 24, getWidth(), 20 });
}
}
