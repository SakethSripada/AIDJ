#pragma once

#include "control/script/Statements.h"
#include "plan/SetPlan.h"
#include <map>
#include <set>
#include <span>

namespace spritz::control
{
/** A command of scripts, with an example that works wherever i7, i8 and i9 are in the plan. */
struct CommandHelp
{
    std::string_view name;
    std::string_view example;                   // all arguments, with their defaults or typical values
    std::string_view description;
    bool isOfItem = false;                      // written i9.loop(...)
};

std::span<const CommandHelp> planCommands();

/** Carries out statements on a copy of a plan. Afterwards every two neighbors have a mix between them, and the
    styles have written their lanes again where something around them has changed. */
class PlanEditor
{
public:
    PlanEditor (plan::SetPlan, const TrackSource&, std::string author, std::string why);

    /** Everything that is wrong, line by line, or a finished plan(). */
    Status run (const std::vector<Statement>&);

    const plan::SetPlan& plan() const                       { return edited; }
    const std::vector<std::string>& notices() const         { return notes; }

private:
    plan::SetPlan edited;
    const TrackSource& tracks;
    std::string author, why;

    std::map<std::string, std::string> names;               // "a" is "i12", until the script ends
    std::set<std::string> lostNames;                        // of calls that failed; not worth a second complaint
    std::set<int> touchedMixes;
    std::vector<std::string> notes;
    int lastMix = 0;                                        // for lanes written under a mix

    Status run (const Statement&);
    Status runCall (const Statement&);
    Status runMixLine (const Statement&);

    // Each returns the ref of what it made, or nothing.
    Result<std::string> add (Arguments&), mix (Arguments&), replace (Arguments&), move (Arguments&), remove (Arguments&),
                        layer (Arguments&), hit (Arguments&), perform (Arguments&);
    Result<std::string> loop (std::string_view object, Arguments&), unloop (std::string_view object, Arguments&),
                        skip (std::string_view object, Arguments&), unskip (std::string_view object, Arguments&);

    Status setItem (plan::Item&, const Statement&);
    Status setMix (plan::Mix&, const Statement&);
    Status setLayer (plan::Layer&, const Statement&);
    Status setHit (plan::Hit&, const Statement&);
    Status setGesture (plan::Gesture&, const Statement&);
    Status check (const plan::Gesture&) const;              // whether it fits where it is

    Result<std::string> refOf (std::string_view) const;     // resolves names
    Result<plan::Item*> itemAt (std::string_view);
    Result<plan::Mix*> mixAt (std::string_view);
    Result<TrackRef> trackAt (std::string_view) const;

    Result<plan::Mix*> connect (int from, int to);
    int insertItem (const Track&, int after);               // after 0: at the end
    void removeItem (int id);
    void repairMixes();
    void leaveToStyle (plan::Mix&) const;
    Status finish();

    int newId()                                             { return edited.nextId++; }
};
}
