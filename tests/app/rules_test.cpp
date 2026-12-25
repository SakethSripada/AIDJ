#include "Scratch.h"
#include "app/Notices.h"
#include "app/Store.h"
#include <catch2/catch_test_macros.hpp>

using namespace spritz;
using namespace spritz::app;
using State = devices::CardStatus::State;
using Does = Notice::Does;

TEST_CASE ("the bar offers another card but never takes it", "[app]")
{
    Situation s;
    s.card.state = State::running;
    s.card.name = "DDJ-400";
    CHECK (noticeFor (s).text.empty());

    s.card.state = State::lost;
    s.usualCard = "MacBook Pro Speakers";
    const auto lost = noticeFor (s);
    CHECK (lost.text == "DDJ-400 is disconnected. The set waits for it");
    REQUIRE (lost.choices.size() == 2);
    CHECK (lost.choices[0].name == "Use MacBook Pro Speakers");
    CHECK (lost.choices[0].does == Does::useUsualCard);

    s.usualCard = "DDJ-400";
    CHECK (noticeFor (s).choices.size() == 1);

    s.card.state = State::waiting;
    const auto back = noticeFor (s);
    REQUIRE (back.choices.size() == 1);
    CHECK (back.choices[0].does == Does::goOn);
}

TEST_CASE ("an interrupted set can go on, once there is a card", "[app]")
{
    Situation s;
    s.isInterrupted = true;
    s.track = "Undertow";
    s.card.problem = "It is used by another program";
    CHECK (noticeFor (s).choices.front().does == Does::openSettings);
    s.card.state = State::running;
    CHECK (noticeFor (s).text == "The set was interrupted. It goes on with Undertow");
    CHECK (noticeFor (s).choices.front().does == Does::goOn);
}

TEST_CASE ("settings are there again the next time", "[app]")
{
    const test::Scratch scratch;
    devices::CardSettings card;
    card.output = "Interface \"Zwei\" \xc3\xbc";
    card.booth = 4;
    session::AgentInfo claude, other;
    claude.name = "Claude";
    claude.client = "claude-ai";
    other.name = "Claude-2";
    other.client = "codex";
    {
        Store store (scratch.folder);
        CHECK (store.card() == devices::CardSettings());
        store.setCard (card);
        store.setRecording ({ "/sets", true, true });
        store.setLayout ({ "0 0 1300 800", "{\"waves\":200}", true, false });
        booth::Settings playing;
        playing.cueMode = booth::Settings::CueMode::cuePlay;
        playing.snapBeats = 4;
        playing.repeatsTheEnd = false;
        playing.brakeSeconds = 2;
        store.setPlaying (playing);
        store.setMixer ({ { "gain", 0.7f }, { "side1", -1.0f } });
        store.noteAsked (claude);
        store.save();
    }
    Store store (scratch.folder);
    CHECK (store.card() == card);
    CHECK (store.recording() == ui::RecordingChoice { "/sets", true, true });
    CHECK (store.layout().hasFourDecks);
    CHECK (store.layout().look == "{\"waves\":200}");
    CHECK (store.playing().cueMode == booth::Settings::CueMode::cuePlay);
    CHECK (store.playing().snapBeats == 4.0);
    CHECK_FALSE (store.playing().repeatsTheEnd);
    CHECK (store.playing().startsAtFirstCue);
    CHECK (store.playing().brakeSeconds == 2.0f);
    CHECK (store.mixer() == std::map<juce::String, float> { { "gain", 0.7f }, { "side1", -1.0f } });
    CHECK (store.wasAsked (claude));
    CHECK_FALSE (store.wasAsked (other));
}
