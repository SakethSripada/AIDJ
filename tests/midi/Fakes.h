#pragma once

#include "midi/Controller.h"
#include <catch2/catch_test_macros.hpp>
#include <cmath>
#include <deque>
#include <map>
#include <memory>
#include <sstream>

/** A desk that writes down what it is asked for and plays along simply: values keep, decks turn as they are told. */
namespace spritz::midi::test
{
class FakeDesk : public Desk
{
public:
    std::vector<std::string> log;
    std::array<DeckView, 4> decks;
    std::map<std::pair<int, int>, float> values;
    std::array<float, 4> filters {}, tempos { 0.5f, 0.5f, 0.5f, 0.5f };
    std::array<float, 4> rates {};
    std::array<double, 4> nudged {};
    std::array<bool, 4> isScratching {};
    int samples = 0;
    std::array<std::deque<double>, 4> reported;         // places, if the deck reports late
    std::size_t lateBy = 0;                             // milliseconds

    FakeDesk()
    {
        for (auto& d : decks) d.isLoaded = true, d.length = 300, d.seconds = 60, d.bpm = 120;
    }

    std::string take()
    {
        std::string all;
        for (auto& l : log) all += (all.empty() ? "" : "; ") + l;
        log.clear();
        return all;
    }

    void run (double seconds)
    {
        for (std::size_t d = 0; d < 4; ++d)
        {
            decks[d].seconds += seconds * (isScratching[d] ? rates[d] : decks[d].isPlaying ? 1.0f : 0.0f);
            reported[d].push_back (decks[d].seconds);
            if (reported[d].size() > lateBy + 1) reported[d].pop_front();
        }
    }

    template <class... T>
    void note (const T&... parts)
    {
        std::ostringstream s;
        (s << ... << parts);
        log.push_back (s.str());
    }

    static std::string name (booth::Button b, int argument)
    {
        Action a;
        a.does = Does::button;
        a.button = b;
        a.argument = argument;
        return textOf (a);
    }

    DeckView deck (int d) const override
    {
        auto view = decks[(std::size_t) d];
        if (lateBy > 0 && ! reported[(std::size_t) d].empty()) view.seconds = reported[(std::size_t) d].front();
        return view;
    }
    float value (engine::ParamId p) const override
    {
        const auto v = values.find ({ p.scope, p.index });
        return v == values.end() ? engine::infoFor (p).defaultValue : v->second;
    }

    void press (int d, booth::Button b, int a) override                 { note (d + 1, " ", name (b, a)); }
    void release (int d, booth::Button b, int a) override               { note (d + 1, " ", name (b, a), " up"); }
    void set (engine::ParamId p, float v) override
    {
        values[{ p.scope, p.index }] = v;
        note (p.isMaster() ? 0 : p.scope + 1, " ", engine::infoFor (p).id, "=", std::round (v * 100) / 100);
    }
    void hold (engine::ParamId p) override                              { note ("hold ", engine::infoFor (p).id); }
    void letGo (engine::ParamId p) override                             { note ("let go ", engine::infoFor (p).id); }
    float filter (int d) const override                                 { return filters[(std::size_t) d]; }
    void setFilter (int d, float v) override                            { filters[(std::size_t) d] = v; note (d + 1, " filter=", std::round (v * 100) / 100); }
    float tempo (int d) const override                                  { return tempos[(std::size_t) d]; }
    void setTempo (int d, float v) override                             { tempos[(std::size_t) d] = v; note (d + 1, " tempo=", std::round (v * 100) / 100); }
    void nextTempoRange (int d) override                                { note (d + 1, " tempoRange"); }
    void nudge (int d, double beats) override                           { nudged[(std::size_t) d] += beats; note (d + 1, " nudge"); }
    void scratch (int d, float r) override                              { isScratching[(std::size_t) d] = true; rates[(std::size_t) d] = r; }
    void endScratch (int d) override                                    { isScratching[(std::size_t) d] = false; note (d + 1, " endScratch"); }
    void seek (int d, double s) override                                { decks[(std::size_t) d].seconds = s; note (d + 1, " seek"); }
    void load (int d) override                                          { note (d + 1, " load"); }
    void eject (int d) override                                         { note (d + 1, " eject"); }
    void giveBack (int d) override                                      { note (d + 1, " giveBack"); }
    void browse (int n) override                                        { note ("browse ", n); }
    void browseLists (int n) override                                   { note ("lists ", n); }
    void open() override                                                { note ("open"); }
    void sample (int n, bool isDown) override                           { note ("sample ", n + 1, isDown ? "" : " up"); samples = isDown ? samples | 1 << n : samples; }
    bool samplePlays (int n) const override                             { return (samples >> n & 1) != 0; }
    float masterLevel() const override                                  { return 0.5f; }
};

inline std::shared_ptr<const Mapping> mappingOf (const std::string& json)
{
    auto m = readMapping (json);
    if (! m) FAIL (m.error().message);
    return std::make_shared<const Mapping> (std::move (*m));
}

/** A controller with a desk and a clock, played with messages as text. */
struct Rig
{
    FakeDesk desk;
    double now = 10;
    Controller controller;
    std::map<Address, int> lamps;                       // as the device shows them
    std::vector<std::pair<double, Bytes>> sent;

    explicit Rig (const std::string& json, std::array<int, 2> decks = { 0, 1 }) : controller (mappingOf (json), desk, decks) {}
    explicit Rig (std::shared_ptr<const Mapping> m) : controller (std::move (m), desk) {}

    void send (const std::string& hex)
    {
        const auto bytes = readBytes (hex);
        REQUIRE (bytes);
        Message m;
        REQUIRE (Message::read (bytes->data(), bytes->size(), m));
        controller.receive (m, now);
    }

    /** What the desk was asked for by this message. */
    std::string play (const std::string& hex)
    {
        desk.log.clear();
        send (hex);
        return desk.take();
    }

    void pass (double seconds)
    {
        for (const auto end = now + seconds; now < end - 1e-9;)
        {
            now += 0.001;
            desk.run (0.001);
            controller.tick (now);
            for (auto& bytes : controller.output (now))
            {
                sent.emplace_back (now, bytes);
                Message m;
                if (Message::read (bytes.data(), bytes.size(), m)) lamps[m.at] = m.value;
            }
        }
    }
};
}
