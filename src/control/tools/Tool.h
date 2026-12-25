#pragma once

#include "control/Agent.h"
#include "control/Format.h"
#include "mcp/protocol/Json.h"

/** The tools, one function each. Every one gets the same picture of the program and answers with text. */
namespace spritz::control
{
struct Call
{
    Host& host;
    const mcp::Json& arguments;                 // checked against the tool's schema
    std::shared_ptr<const session::State> state;
    session::Actor by;
    std::string client {};

    /** For what takes long: hears how far it is, from 0 to 1, and says whether to go on. */
    Host::KeepGoing keepGoing = [] (double) { return true; };

    std::string text (const char* name) const   { return arguments.value (name, std::string()); }
    std::optional<int> number (const char* name) const
    {
        const auto found = arguments.find (name);
        return found == arguments.end() ? std::nullopt : std::optional ((int) found->get<double>());
    }
};

struct Answer
{
    std::string text;
    std::vector<std::string> pictures {};       // PNG
};

using ToolReply = Result<Answer>;

ToolReply statusTool (const Call&);
ToolReply libraryTool (const Call&);
ToolReply trackTool (const Call&);
ToolReply planTool (const Call&);
ToolReply editTool (const Call&, std::vector<Agent::Done>&);
ToolReply suggestTool (const Call&);            // slow
ToolReply auditionTool (const Call&);           // slow
ToolReply reviewTool (const Call&);
ToolReply liveTool (const Call&);
ToolReply requestsTool (const Call&);
ToolReply sessionTool (const Call&);
ToolReply jobsTool (const Call&);
ToolReply helpTool (const Call&);

/** An error that says what is missing and who can change that, if the caller may not do this. */
Status mustBeAllowed (const session::Actor&, session::Permission needed, std::string_view toDoWhat);

/** The track that 't812' or 'i7' stands for. */
Result<TrackRef> trackFor (const Call&, std::string_view ref);
}
