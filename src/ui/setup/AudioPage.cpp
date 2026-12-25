#include "AudioPage.h"

namespace spritz::ui
{
namespace
{
constexpr int noneId = 1, firstId = 2;

juce::String rateText (double rate)             { return juce::String (rate / 1000.0, std::fmod (rate, 1000.0) == 0.0 ? 0 : 1) + " kHz"; }
juce::String milliseconds (double seconds)      { return juce::String (seconds * 1000.0, 1) + " ms"; }
}

AudioPage::AudioPage (SetupHost& h) : SetupPage (h)
{
    addAndMakeVisible (form);
    driverRow = form.addRow ("Driver", driver, 300);
    cardRow = form.addRow ("Sound card", card, 300);
    rateRow = form.addRow ("Sample rate", rate, 140);
    bufferRow = form.addRow ("Buffer", buffer, 200);
    masterRow = form.addRow ("Master", master, 300);
    headphonesRow = form.addRow ("Headphones", headphones, 300);
    boothRow = form.addRow ("Booth", booth, 300);
    micRow = form.addRow ("Microphone", mic, 300);

    driver.onChange = [this] (int id) { change ([&] (auto& s) { s = {}; s.driver = drivers[(std::size_t) (id - firstId)]; }); };
    card.onChange = [this] (int id)
    {
        // Rates, buffers and channels of the old one mean nothing on another.
        change ([&] (auto& s)
        {
            const auto old = s;
            s = {};
            s.driver = old.driver;
            s.mic = old.mic;
            s.micChannel = old.micChannel;
            s.micIsStereo = old.micIsStereo;
            s.output = id == noneId ? std::string() : cards[(std::size_t) (id - firstId)];
        });
    };
    rate.onChange = [this] (int id) { change ([&] (auto& s) { s.rate = rates[(std::size_t) (id - firstId)]; }); };
    buffer.onChange = [this] (int id) { change ([&] (auto& s) { s.buffer = id; }); };
    master.onChange = [this] (int id) { change ([&] (auto& s) { s.master = id - firstId; if (s.cue == s.master) s.cue = s.none; if (s.booth == s.master) s.booth = s.none; }); };
    booth.onChange = [this] (int id) { change ([&] (auto& s) { s.booth = id == noneId ? s.none : id - firstId; if (s.cue == s.booth) s.cue = s.none; }); };
    headphones.onChange = [this] (int id)
    {
        change ([&] (auto& s)
        {
            s.headphones.clear();
            s.cue = s.none;
            s.split = false;
            if (id == noneId) return;
            const auto& choice = headphoneChoices[(std::size_t) (id - firstId)];
            if (choice.isSplit) s.split = true;
            else if (choice.name.empty()) s.cue = choice.channel; else s.headphones = choice.name;
            if (s.booth == s.cue) s.booth = s.none;
        });
    };
    mic.onChange = [this] (int id)
    {
        change ([&] (auto& s)
        {
            const auto choice = id == noneId ? Choice {} : micChoices[(std::size_t) (id - firstId)];
            s.mic = choice.name;
            s.micChannel = choice.channel;
            s.micIsStereo = choice.isStereo;
        });
    };
}

void AudioPage::change (const std::function<void (devices::CardSettings&)>& how)
{
    auto s = host.cardSettings();
    how (s);
    host.setCard (s);
    refresh();
}

/** By the numbers on the back of the card, which count from 1. */
juce::String AudioPage::pairText (int first) const     { return "Outputs " + juce::String (first + 1) + " and " + juce::String (first + 2); }

void AudioPage::refresh()
{
    // Menus are only made anew when something in them is different, because one may be open.
    juce::StringArray all;
    for (auto& list : { host.outputs(), host.inputs() }) for (auto& c : list) all.addArray ({ text (c.driver), text (c.name), c.isUsual ? "*" : "" });
    const auto options = host.cardOptions();
    for (auto r : options.rates) all.add (juce::String (r));
    for (auto b : options.buffers) all.add (juce::String (b));
    all.add (juce::String (options.outputs.size()) + "/" + juce::String (options.inputs.size()));
    const auto status = host.card();
    all.addArray ({ text (host.cardSettings().toText()), text (status.driver), text (status.name), juce::String ((int) status.state), juce::String (status.rate), juce::String (status.buffer) });
    if (const auto now = all.joinIntoString ("|"); std::exchange (shown, now) != now) fill();
    showNotes();
}

void AudioPage::fill()
{
    const auto chosen = host.cardSettings();
    const auto status = host.card();
    const auto options = host.cardOptions();
    const auto outputs = host.outputs(), inputs = host.inputs();
    const auto usedDriver = ! status.driver.empty() ? status.driver : ! chosen.driver.empty() ? chosen.driver : outputs.empty() ? std::string() : outputs.front().driver;
    const bool isOpen = status.rate > 0;

    drivers.clear();
    for (auto& c : outputs) if (std::find (drivers.begin(), drivers.end(), c.driver) == drivers.end()) drivers.push_back (c.driver);
    std::vector<Dropdown::Item> items;
    for (int i = 0; auto& d : drivers) items.push_back ({ firstId + i++, text (d) });
    driver.setItems (items);
    driver.setSelected (firstId + (int) (std::find (drivers.begin(), drivers.end(), usedDriver) - drivers.begin()));
    form.setRowVisible (driverRow, drivers.size() > 1);

    cards.clear();
    std::string usual;
    for (auto& c : outputs)
    {
        if (c.driver != usedDriver) continue;
        cards.push_back (c.name);
        if (c.isUsual) usual = c.name;
    }
    const bool isMissing = ! chosen.output.empty() && std::find (cards.begin(), cards.end(), chosen.output) == cards.end();
    if (isMissing) cards.push_back (chosen.output);
    items = { { noneId, "What the system uses" + (usual.empty() ? juce::String() : " (" + text (usual) + ")") } };
    for (int i = 0; auto& c : cards) { items.push_back ({ firstId + i, text (c) + (isMissing && c == chosen.output ? " (not connected)" : ""), i == 0 }); ++i; }
    card.setItems (items);
    card.setSelected (chosen.output.empty() ? noneId : firstId + (int) (std::find (cards.begin(), cards.end(), chosen.output) - cards.begin()));

    rates = options.rates;
    items.clear();
    for (int i = 0; const double r : rates) { items.push_back ({ firstId + i, rateText (r) }); if (r == status.rate) rate.setSelected (firstId + i); ++i; }
    rate.setItems (items);
    items.clear();
    for (const int b : options.buffers) if (b >= 32 && b <= 4096) items.push_back ({ b, juce::String (b) + " samples (" + milliseconds (b / juce::jmax (1.0, status.rate)) + ")" });
    buffer.setItems (items);
    buffer.setSelected (status.buffer);

    std::vector<Dropdown::Item> pairs;
    for (int c = 0; c + 1 < (int) options.outputs.size(); c += 2) pairs.push_back ({ firstId + c, pairText (c), c == 0 });
    master.setItems (pairs);
    master.setSelected (firstId + (chosen.master < (int) options.outputs.size() ? chosen.master : 0));

    items = { { noneId, "None" } };
    for (auto& p : pairs) if (p.id != master.getSelected()) items.push_back (p);
    if (items.size() > 1) items[1].startsGroup = true;
    booth.setItems (items);
    booth.setSelected (status.hasBooth ? firstId + chosen.booth : noneId);

    headphoneChoices.clear();
    items = { { noneId, "None" } };
    int selected = noneId;
    const auto addHeadphones = [&] (Choice c, const juce::String& name, bool isSelected, bool startsGroup)
    {
        headphoneChoices.push_back (std::move (c));
        const int id = firstId + (int) headphoneChoices.size() - 1;
        items.push_back ({ id, name, startsGroup });
        if (isSelected) selected = id;
    };
    for (int c = 0; auto& p : pairs)
    {
        if (p.id != master.getSelected()) addHeadphones ({ {}, c, true }, p.text, chosen.headphones.empty() && ! chosen.split && chosen.cue == c && status.hasCue, items.size() == 1);
        c += 2;
    }
    addHeadphones ({ {}, 0, false, true }, "The right side of the master, for a splitter cable", status.isSplit, items.size() == 1);
    bool isFirst = true;
    for (auto& c : outputs) if (c.driver == usedDriver && c.name != status.name) addHeadphones ({ c.name }, text (c.name), chosen.headphones == c.name, std::exchange (isFirst, false));
    if (! chosen.headphones.empty() && selected == noneId) addHeadphones ({ chosen.headphones }, text (chosen.headphones) + " (not connected)", true, isFirst);
    headphones.setItems (items);
    headphones.setSelected (selected);

    micChoices.clear();
    items = { { noneId, "None" } };
    selected = noneId;
    const auto addMic = [&] (Choice c, const juce::String& name, bool startsGroup)
    {
        const bool isSelected = c.name == chosen.mic && c.channel == chosen.micChannel && c.isStereo == chosen.micIsStereo;
        micChoices.push_back (std::move (c));
        const int id = firstId + (int) micChoices.size() - 1;
        items.push_back ({ id, name, startsGroup });
        if (isSelected) selected = id;
    };
    for (auto& c : inputs)
    {
        if (c.driver != usedDriver) continue;
        // Only of the open one is it known how many inputs there are.
        const int count = c.name == chosen.mic && ! options.inputs.empty() ? (int) options.inputs.size() : 1;
        for (int i = 0; i < count; ++i) addMic ({ c.name, i, false }, text (c.name) + ", input " + juce::String (i + 1), i == 0);
        for (int i = 0; i + 1 < count; i += 2) addMic ({ c.name, i, true }, text (c.name) + ", inputs " + juce::String (i + 1) + " and " + juce::String (i + 2), false);
    }
    if (! chosen.mic.empty() && selected == noneId) addMic ({ chosen.mic, chosen.micChannel, chosen.micIsStereo }, text (chosen.mic) + " (not connected)", true);
    mic.setItems (items);
    mic.setSelected (selected);

    for (auto* c : { &rate, &buffer, &master, &headphones, &booth }) c->setEnabled (isOpen);
    master.setEnabled (isOpen && pairs.size() > 1);
    form.setRowVisible (boothRow, options.outputs.size() >= 4);
}

void AudioPage::showNotes()
{
    using State = devices::CardStatus::State;
    const auto status = host.card();
    const auto chosen = host.cardSettings();

    if (status.state == State::running || status.state == State::waiting)
    {
        const auto sound = "Sound arrives " + milliseconds (status.latency) + " after a key or button";
        if (status.isLate()) form.setNote (cardRow, sound + ". That is too late to play along, as with all wireless headphones and speakers", true);
        else                 form.setNote (cardRow, sound + (status.overloads > 0 ? ". It has run dry " + juce::String (status.overloads) + (status.overloads == 1 ? " time" : " times") : juce::String()));
    }
    else form.setNote (cardRow, status.problem.empty() ? juce::String ("No sound card is open") : text (status.problem), true);

    form.setNote (bufferRow, status.overloads > 0 ? "If the sound crackles, choose a larger one" : "");
    if (! status.headphonesProblem.empty())     form.setNote (headphonesRow, text (chosen.headphones) + ": " + text (status.headphonesProblem), true);
    else if (! status.headphones.empty())       form.setNote (headphonesRow, "On a card of their own. Its clock is followed, and it is heard a little later than the master");
    else if (status.rate > 0 && ! status.hasCue) form.setNote (headphonesRow, "Listening ahead needs four outputs, a second card, or a splitter cable");
    else if (status.isSplit)                    form.setNote (headphonesRow, "The speakers get the left side of the cable and the headphones the right, both in mono");
    else                                        form.setNote (headphonesRow, "");
}
}
