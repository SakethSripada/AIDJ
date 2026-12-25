#pragma once

#include "session/Session.h"
#include "session/work/Workers.h"
#include <fstream>

namespace spritz::session
{
/** Writes down what a set needs to go on after the program was killed, line by line into a file beside the library.
    Writing happens on a thread of its own, so a slow disk holds up nobody. */
class Journal
{
public:
    /** Where the music was. */
    struct Position { int item = 0; double bar = 0; bool isPlaying = false; };

    struct Memory
    {
        std::vector<Revision> history;
        std::shared_ptr<const plan::SetPlan> plan;
        std::optional<Position> position;       // only if the program ended without stopping the set
        std::string goal, notes, houseRules, set;
        bool autopilotIsOn = true;
        std::vector<Request> requests;
        std::vector<std::string> openFolders;
        std::uint64_t lastEvent = 0;
        int lastProposal = 0, lastJob = 0;
    };

    /** Reads what is there and goes on after it. An empty name keeps no journal. */
    Journal (std::string file, bool hasThread);
    ~Journal();

    const Memory& found() const                 { return memory; }

    void note (const Revision&, const plan::SetPlan&);
    void note (const Position&);
    void note (const State&, const std::string& set);        // everything but the plan
    void close();                               // the set was ended on purpose, or there was none

private:
    const std::string file;
    Memory memory;
    std::ofstream out;                          // the writer's, like what follows
    std::int64_t written = 0;
    std::string lastPlan, lastState;
    Workers writer;

    void read();
    void append (std::string line, std::string* keep = nullptr);
    void startAfresh();
};
}
