#include "NextPanel.h"
#include "ui/agent/AgentLine.h"
#include "ui/theme/Surface.h"

namespace spritz::ui
{
NextPanel::NextPanel (Source& s, const PlannedMoves& m) : source (s), moves (m)
{
    setOpaque (true);
    setTitle ("Next");
    for (auto* c : std::initializer_list<juce::Component*> { &tabs, &list, &keepPlaying, &mixSooner, &skipNext }) addAndMakeVisible (c);
    for (auto* c : std::initializer_list<juce::Component*> { &undo, &note, &accept, &decline }) addChildComponent (c);

    tabs.onChange = [this] (int i) { showPage ((Page) i); };
    list.onClick = [this] (const PanelRow& row) { if (row.beat >= 0.0 && onLook) onLook (row.beat); };

    keepPlaying.setHint ("Stay on this track for 32 more bars");
    keepPlaying.onClick = [this] { source.keepPlaying (32); };
    mixSooner.setHint ("Bring the next mix forward");
    mixSooner.onClick = [this] { openSoonerMenu(); };
    skipNext.setHint ("Take the next track out of the set. What comes after it follows instead");
    skipNext.onClick = [this] { if (const auto* mix = nextMix()) edit ("remove(i" + juce::String (mix->to) + ")", "Skip the next track"); };
    undo.setHint ("Take back the last change of the plan, whoever made it");
    undo.onClick = [this] { source.undo(); };

    accept.setToggleState (true, juce::dontSendNotification);
    accept.onClick = [this] { source.answerProposal (proposal, true); };
    decline.onClick = [this] { source.answerProposal (proposal, false); };
    note.onReturnKey = [this]
    {
        if (const auto text = note.getText().trim(); text.isNotEmpty())
        {
            source.request (text.toStdString());
            showPage (Page::log);            // where it stands, and later the answer
        }
        note.clear();
    };
    note.onEscapeKey = [this] { note.clear(); giveAwayKeyboardFocus(); };
}

void NextPanel::showPage (Page p)
{
    page = p;
    tabs.setSelected ((int) p);
    for (auto* b : { &keepPlaying, &mixSooner, &skipNext }) b->setVisible (p == Page::next);
    undo.setVisible (p == Page::log);
    note.setVisible (p != Page::next);
    list.setLeadWidth (p == Page::next ? 58 : 44);
    list.select (0);
    updateProposal();
    frame();
    resized();
    repaint();
}

void NextPanel::showMix (int id)
{
    showPage (Page::next);
    list.select (id);
}

const plan::Mix* NextPanel::nextMix() const
{
    const auto* state = moves.state();
    if (state == nullptr || state->plan == nullptr || state->timeline == nullptr) return nullptr;
    for (auto& m : state->timeline->mixes) if (m.startBeat > source.snapshot().beat) return state->plan->mix (m.id);
    return nullptr;
}

void NextPanel::updateProposal()
{
    const auto* state = moves.state();
    const auto* p = state != nullptr && ! state->proposals.empty() ? &state->proposals.front() : nullptr;
    const int now = p != nullptr && page == Page::next ? p->id : 0;
    if (std::exchange (proposal, now) == now) return;
    proposalText = p != nullptr ? juce::String (p->author) + " suggests: " + juce::String (p->label) : juce::String();
    proposalWhy = p != nullptr ? juce::String (p->why) : juce::String();
    accept.setVisible (proposal != 0);
    decline.setVisible (proposal != 0);
    resized();
    repaint();
}

void NextPanel::frame()
{
    updateProposal();
    const auto& now = source.snapshot();
    const bool hasNext = nextMix() != nullptr;
    for (auto* b : { &keepPlaying, &mixSooner, &skipNext }) { b->setEnabled (hasNext); b->setReasonWhenDisabled ("No mix is planned"); }
    const auto* state = moves.state();
    undo.setEnabled (state != nullptr && ! state->history.empty());

    switch (page)
    {
        case Page::next:    list.show (nextRows (moves, now), "Nothing is planned. Ask your agent to plan a set, or load a deck and play."); break;
        case Page::queue:   list.show (queueRows (moves, now, [this] (TrackId id) { return source.track (id); }), "No tracks are in the set. Drop some on the strip at the top."); break;
        case Page::log:     list.show (logRows (state, juce::Time::currentTimeMillis()), "Changes to the set are listed here, with who made them and why."); break;
    }
}

void NextPanel::openSoonerMenu()
{
    const auto* mix = nextMix();
    if (mix == nullptr) return;
    juce::PopupMenu menu;
    for (const int bars : { 8, 16, 32 })
        menu.addItem (juce::String (bars) + " bars sooner", mix->atBar >= bars, false, [safe = SafePointer (this), bars, id = mix->id]
                      { if (safe) safe->edit ("x" + juce::String (id) + ".at -= " + juce::String (bars), "Mix sooner"); });
    menu.addSeparator();
    menu.addItem ("As soon as possible", [safe = SafePointer (this)] { if (safe) safe->source.skipToNext(); });
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (mixSooner));
}

void NextPanel::edit (const juce::String& script, const juce::String& label)
{
    source.edit (script.toStdString(), label.toStdString(), [safe = SafePointer (this)] (std::string problem)
    {
        if (safe && ! problem.empty() && safe->onProblem) safe->onProblem (juce::String (problem));
    });
}

void NextPanel::resized()
{
    auto area = getLocalBounds();
    tabs.setBounds (area.removeFromTop (28).withTrimmedLeft (12).withTrimmedTop (5));
    auto bottom = area.removeFromBottom (36).reduced (12, 7);
    const int width = (bottom.getWidth() - 2 * 6) / 3;
    keepPlaying.setBounds (bottom.withWidth (width));
    mixSooner.setBounds (bottom.withWidth (width).translated (width + 6, 0));
    skipNext.setBounds (bottom.withLeft (mixSooner.getRight() + 6));
    undo.setBounds (bottom.withLeft (bottom.getRight() - 66));
    note.setBounds (page == Page::log ? bottom.withTrimmedRight (72) : bottom);

    if (proposal != 0)
    {
        auto card = proposalArea();
        area.setTop (card.getBottom() + 4);
        auto row = card.removeFromBottom (30).reduced (8, 4);
        accept.setBounds (row.removeFromLeft (72));
        row.removeFromLeft (6);
        decline.setBounds (row.removeFromLeft (72));
    }
    list.setBounds (area.withTrimmedTop (4));
}

void NextPanel::paint (juce::Graphics& g)
{
    g.fillAll (color::panel);
    if (proposal == 0) return;
    auto card = proposalArea();
    fillRounded (g, card.toFloat(), color::agentDim, size::radiusControl);
    card.reduce (8, 5);
    g.setColour (color::text);
    drawText (g, proposalText, TextStyle::strong, card.removeFromTop (18));
    g.setColour (color::agentText);
    drawText (g, proposalWhy, TextStyle::label, card.removeFromTop (15));
}
}
