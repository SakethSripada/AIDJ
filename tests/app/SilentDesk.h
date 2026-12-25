#pragma once

#include "midi/Desk.h"

namespace spritz::test
{
/** A booth without decks, for controllers that only have to be there. */
struct SilentDesk final : midi::Desk
{
    midi::DeckView deck (int) const override                    { return {}; }
    float value (engine::ParamId) const override                { return 0; }
    void press (int, booth::Button, int) override               {}
    void release (int, booth::Button, int) override             {}
    void set (engine::ParamId, float) override                  {}
    void hold (engine::ParamId) override                        {}
    void letGo (engine::ParamId) override                       {}
    float filter (int) const override                           { return 0; }
    void setFilter (int, float) override                        {}
    float tempo (int) const override                            { return 0.5f; }
    void setTempo (int, float) override                         {}
    void nextTempoRange (int) override                          {}
    void nudge (int, double) override                           {}
    void scratch (int, float) override                          {}
    void endScratch (int) override                              {}
    void seek (int, double) override                            {}
    void load (int) override                                    {}
    void eject (int) override                                   {}
    void giveBack (int) override                                {}
    void browse (int) override                                  {}
    void browseLists (int) override                             {}
    void open() override                                        {}
    void sample (int, bool) override                            {}
    bool samplePlays (int) const override                       { return false; }
    float masterLevel() const override                          { return 0; }
};
}
