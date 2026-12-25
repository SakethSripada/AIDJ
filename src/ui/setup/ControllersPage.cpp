#include "ControllersPage.h"

namespace spritz::ui
{
namespace
{
constexpr std::array<std::pair<const char*, const char*>, 7> deckChoices {{ { "left", "Left deck" }, { "right", "Right deck" }, { "1", "Deck 1" }, { "2", "Deck 2" }, { "3", "Deck 3" }, { "4", "Deck 4" }, { "", "No deck" } }};

midi::Suits suitsOf (midi::Learned::Kind kind)
{
    switch (kind)
    {
        case midi::Learned::Kind::button:   return midi::Suits::buttons;
        case midi::Learned::Kind::knob:     return midi::Suits::knobs;
        case midi::Learned::Kind::encoder:  return midi::Suits::encoders;
        case midi::Learned::Kind::wheel:    break;
    }
    return midi::Suits::wheels;
}

const char* nameOf (midi::Learned::Kind kind)
{
    constexpr std::array names { "a button", "a knob or fader", "a knob without ends", "a jog wheel" };
    return names[(std::size_t) kind];
}
}

juce::String nameOfAction (const std::string& action)
{
    if (const auto param = engine::findDeckParam (0, action)) return text (std::string (engine::infoFor (*param).name));
    for (auto& p : engine::masterParameters()) if (p.id == action) return text (std::string (p.name));

    juce::String words;
    for (const char c : action)
    {
        const bool isUpper = juce::CharacterFunctions::isUpperCase (c);
        if (isUpper) words << ' ';
        words << (juce::juce_wchar) (isUpper ? juce::CharacterFunctions::toLowerCase (c) : c == '.' ? ' ' : c);
    }
    return words.substring (0, 1).toUpperCase() + words.substring (1);
}

//==============================================================================
LearnPanel::LearnPanel (midi::Controllers& c) : controllers (c)
{
    for (auto* child : std::initializer_list<juce::Component*> { &action, &deck, &assign, &again, &done }) addAndMakeVisible (child);

    std::vector<Dropdown::Item> items;
    for (int i = 0; auto& [id, name] : deckChoices) { items.push_back ({ i + 1, name, i == 2 || i == 6 }); ++i; }
    deck.setItems (items);
    deck.setSelected (1);
    action.setTextWhenNone ("Choose what it does");

    action.onChange = [this] (int) { assign.setEnabled (true); };
    assign.onClick = [this] { store(); };
    again.onClick = [this] { controllers.learnAgain(); learned.reset(); said.clear(); isProblem = false; resized(); repaint(); };
    done.onClick = [this] { if (onDone) onDone(); };
}

void LearnPanel::begin (juce::String name)
{
    device = std::move (name);
    learned.reset();
    said.clear();
    isProblem = false;
    resized();
    repaint();
}

void LearnPanel::refresh (double now)
{
    if (learned) return;
    if (const auto found = controllers.learned (now)) offer (*found);
}

void LearnPanel::offer (const midi::Learned& found)
{
    learned = found;
    said.clear();
    isProblem = false;

    actions.clear();
    std::vector<Dropdown::Item> items;
    const auto likely = midi::textOf (midi::likelyAction (found));
    int chosen = 0;
    for (auto& a : midi::allActions())
    {
        const auto read = midi::readAction (a);
        if (! read || ! midi::suits (*read, suitsOf (found.kind))) continue;
        actions.push_back (a);
        items.push_back ({ (int) actions.size(), nameOfAction (a) });
        if (a == likely) chosen = (int) actions.size();
    }
    action.setItems (items);
    action.setSelected (chosen);
    assign.setEnabled (chosen > 0);
    resized();
    repaint();
}

void LearnPanel::store()
{
    if (! learned || action.getSelected() <= 0) return;
    const auto& chosen = actions[(std::size_t) (action.getSelected() - 1)];
    const auto what = midi::readAction (chosen);
    const auto status = what ? controllers.assign (*learned, *what, deckChoices[(std::size_t) juce::jmax (0, deck.getSelected() - 1)].first) : Status (what.error());
    isProblem = ! status;
    said = status ? nameOfAction (chosen) + " is stored. Move the next control" : text (status.error().message);
    if (status)
    {
        learned.reset();
        controllers.learnAgain();
    }
    resized();
    repaint();
}

void LearnPanel::resized()
{
    const bool hasControl = learned.has_value();
    for (auto* c : std::initializer_list<juce::Component*> { &action, &deck, &assign, &again }) c->setVisible (hasControl);

    auto area = getLocalBounds().reduced (12);
    auto row = area.withTrimmedTop (42).withHeight (size::controlHeight);
    action.setBounds (row.removeFromLeft (200));
    row.removeFromLeft (size::relatedGap);
    deck.setBounds (row.removeFromLeft (110));
    row.removeFromLeft (size::relatedGap);
    assign.setBounds (row.removeFromLeft (76));
    auto foot = area.removeFromBottom (size::controlHeight);
    done.setBounds (foot.removeFromRight (76));
    again.setBounds (foot.removeFromLeft (again.idealWidth()));
}

void LearnPanel::paint (juce::Graphics& g)
{
    drawSunk (g, getLocalBounds().toFloat(), size::radiusControl, color::canvas);
    auto area = getLocalBounds().reduced (12, 10);
    g.setColour (color::text);
    drawText (g, learned ? juce::String ("That is ") + nameOf (learned->kind) : said.isNotEmpty() && ! isProblem ? said : "Move one control on " + device, TextStyle::strong, area.removeFromTop (18));

    g.setColour (isProblem ? color::warning : color::text3);
    const auto more = isProblem                          ? said
                    : ! learned                          ? juce::String ("Press a button and let go, turn a knob all the way to the right, or give a wheel a turn. The device plays nothing meanwhile")
                    : ! learned->isCertain               ? juce::String ("If it turns out to run backward, learn it again, turning it to the right first")
                                                         : juce::String();
    drawText (g, more, TextStyle::label, area.removeFromTop (16));
}

//==============================================================================
ControllersPage::ControllersPage (SetupHost& h, midi::Controllers& c, Ports p) : SetupPage (h), controllers (c), ports (std::move (p)), panel (c)
{
    addAndMakeVisible (devices);
    addChildComponent (panel);
    devices.onAction = [this] (const std::string& id) { if (learning == id) stop(); else learn (id); };
    devices.onSecond = [this] (const std::string& id)
    {
        for (auto& d : known) if (d.id == id) if (const auto status = controllers.restoreMapping (d.mapping); ! status) problem = text (status.error().message);
        refresh();
        repaint();
    };
    panel.onDone = [this] { stop(); };
}

void ControllersPage::learn (const std::string& id)
{
    controllers.startLearning (id);
    learning = id;
    for (auto& d : controllers.devices()) if (d.id == id) panel.begin (text (d.name));
    panel.setVisible (true);
    refresh();
}

void ControllersPage::stop()
{
    if (learning.empty()) return;
    controllers.stopLearning();
    learning.clear();
    panel.setVisible (false);
    refresh();
}

void ControllersPage::refresh()
{
    known = controllers.devices();
    if (! learning.empty() && std::none_of (known.begin(), known.end(), [this] (auto& d) { return d.id == learning; })) return stop();
    if (! learning.empty()) panel.refresh (ports.now());

    std::vector<ActionList::Row> rows;
    juce::StringArray lines;
    for (auto& d : known)
    {
        ActionList::Row row { d.id, text (d.name), {}, d.id == learning ? "Stop" : "Learn", d.isOwn ? "Restore" : "" };
        row.note = d.isGeneric ? "Nothing is known about this one. Teach it the controls that you want to use"
                               : "Plays decks " + juce::String (d.decks[0] + 1) + " and " + juce::String (d.decks[1] + 1) + (d.isOwn ? ", with your own changes" : d.tested.empty() ? ". Not tried on the real device yet" : "");
        row.mark = d.isGeneric ? ActionList::Row::Mark::warning : ActionList::Row::Mark::on;
        rows.push_back (std::move (row));
        for (auto& n : d.notes) lines.addIfNotAlreadyThere (text (n));
    }
    for (auto& p : ports.problems()) lines.add (text (p));
    for (auto& p : controllers.problems()) lines.add (text (p));
    devices.setRows (std::move (rows));
    if (std::exchange (notes, lines) != lines) repaint();
    resized();
}

void ControllersPage::resized()
{
    devices.setBounds (0, 0, getWidth(), devices.idealHeight());
    panel.setBounds (0, devices.idealHeight() + 14, getWidth(), LearnPanel::height);
}

void ControllersPage::paint (juce::Graphics& g)
{
    auto area = getLocalBounds();
    if (known.empty())
    {
        g.setColour (color::text);
        drawText (g, "No controller is connected", TextStyle::strong, area.removeFromTop (20));
        g.setColour (color::text3);
        for (auto& line : wrapText ("Plug one in with USB and it is ready in a moment. Any MIDI controller works: those that Spritz DJ doesn't know can be taught.", TextStyle::body, getWidth(), 2))
            drawText (g, line, TextStyle::body, area.removeFromTop (18));
        return;
    }

    area.setTop ((panel.isVisible() ? panel.getBottom() : devices.getBottom()) + 14);
    if (problem.isNotEmpty())
    {
        g.setColour (color::warning);
        drawText (g, problem, TextStyle::label, area.removeFromTop (18));
    }
    g.setColour (color::text3);
    for (auto& note : notes) for (auto& line : wrapText (note, TextStyle::label, getWidth(), 2)) drawText (g, line, TextStyle::label, area.removeFromTop (16));
}
}
