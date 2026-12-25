#pragma once

#include "base/Result.h"
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

/** The text that agents write, cut into statements. It has no loops or conditions, so all of it can be checked
    before any of it takes effect.

        a = add(t812, in=1, out=129)
        x7.out.vocals = 0 9-13:off
        i9.loop(33, len=4)
        x7 i7@97 > i8@1 len=32 style='bass swap'        # as plan('x7') prints it

    The tools live, session and jobs read their calls with it too. */
namespace spritz::control
{
struct Argument
{
    std::string name;                           // empty when given by position
    std::string value;                          // without its quotes
};

struct Statement
{
    enum class Kind { call, assignment, mix };

    Kind kind = Kind::call;
    int line = 1;
    std::string binding;                        // of a call: the name that its result gets
    std::string object;                         // "x7" in x7.out.bass = ..., and in i9.loop(...). May be empty
    std::string name;                           // of the command, or the property: "out.bass"
    char operation = '=';                       // or + and - for += and -=
    std::string value;                          // of an assignment
    std::vector<Argument> arguments;            // of a mix: from, at, to, in, and whatever follows by name
};

/** "line 3: ..." for each line that can't be read. */
Result<std::vector<Statement>> parseStatements (std::string_view script);

/** The same script with ; for its line ends and without its comments. */
std::string onOneLine (std::string_view script);

/** Hands out the arguments of a call one after the other and remembers which are left. */
class Arguments
{
public:
    explicit Arguments (const Statement& s) : given (s.arguments), used (s.arguments.size(), false) {}

    /** By name, or else the next one that has no name if this may be given by position. Null if there is none. */
    const std::string* named (std::string_view name);
    const std::string* next (std::string_view name);

    /** What is wrong if some were not asked for. `known` is for the message. */
    Status finish (std::string_view command, std::string_view known) const;

private:
    const std::vector<Argument>& given;
    std::vector<bool> used;
};

/** Reads 'i7', 't812' and the like; 0 if it isn't one of that letter. */
std::int64_t refNumber (std::string_view text, char letter);

/** The one of the words that `text` is probably meant to be, or empty. */
std::string nearestWord (std::string_view text, const std::vector<std::string>& words);

/** Several problems as one message, without filling an agent's memory if each line has the same. */
std::string joinProblems (const std::vector<std::string>&);
}
