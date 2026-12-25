#include "Statements.h"
#include "base/Text.h"
#include "control/script/Foreign.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <charconv>
#include <iterator>
#include <numeric>

namespace spritz::control
{
namespace
{
using dsp::trimmed;

bool isQuote (char c)           { return c == '\'' || c == '"'; }
bool isNameCharacter (char c)   { return std::isalnum ((unsigned char) c) || c == '_'; }

bool isName (std::string_view text)
{
    return ! text.empty() && ! std::isdigit ((unsigned char) text.front()) && std::all_of (text.begin(), text.end(), isNameCharacter);
}

/** A name with parts, such as x7.out.echo.time. */
bool isPath (std::string_view text)
{
    if (text.empty()) return false;

    for (std::size_t start = 0; start <= text.size();)
    {
        const auto end = std::min (text.find ('.', start), text.size());
        if (! isName (text.substr (start, end - start))) return false;
        start = end + 1;
    }

    return true;
}

/** The places in `text` that are outside of quotes and brackets and where `stops` says yes, as pieces between them. */
template <class Stops>
Result<std::vector<std::string_view>> cut (std::string_view text, Stops stops)
{
    std::vector<std::string_view> pieces;
    std::size_t start = 0;
    char quote = 0;
    int depth = 0;

    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        if (quote != 0)                         { if (c == '\\') ++i; else if (c == quote) quote = 0; }
        else if (isQuote (c))                   quote = c;
        else if (c == '(')                      ++depth;
        else if (c == ')')                      --depth;
        else if (depth == 0 && stops (i))       { pieces.push_back (text.substr (start, i - start)); start = i + 1; }
        if (depth < 0) return Error { "a ) without its (" };
    }

    if (quote != 0) return Error { std::string ("a quote ") + quote + " isn't closed" };
    if (depth > 0) return Error { "a ( isn't closed" };
    pieces.push_back (text.substr (start));
    return pieces;
}

Result<std::string> parseValue (std::string_view text)
{
    if (text.empty()) return Error { "a value is missing" };
    if (! isQuote (text.front())) return std::string (text);

    std::string result;
    for (std::size_t i = 1; i < text.size(); ++i)
    {
        // it\'s or it''s, whichever the agent is used to
        if (text[i] == text.front() && (i + 1 == text.size() || text[i + 1] != text.front()))
            return i + 1 == text.size() ? Result<std::string> (std::move (result)) : Error { "there is something after the quoted text in " + shown (text) };
        if ((text[i] == '\\' || text[i] == text.front()) && i + 1 < text.size()) ++i;
        result += text[i];
    }

    return Error { "a quote isn't closed" };
}

/** name=value, or only a value. */
Result<Argument> parseArgument (std::string_view text)
{
    text = trimmed (text);
    const auto equals = isQuote (text.empty() ? ' ' : text.front()) ? std::string_view::npos : text.find ('=');
    Argument argument;

    if (equals != std::string_view::npos)
    {
        const auto name = trimmed (text.substr (0, equals));
        if (! isName (name)) return Error { shown (name) + " isn't the name of an argument" };
        argument.name = dsp::lowerCase (name);
        text = trimmed (text.substr (equals + 1));
    }

    auto value = parseValue (text);
    if (! value) return Error { value.error().message + (argument.name.empty() ? "" : " after " + argument.name + "=") };
    argument.value = std::move (*value);
    return argument;
}

void setPath (Statement& s, std::string_view path)
{
    // in, out and tempo without an object belong to the mix above.
    const auto dot = path.find ('.');
    const auto first = path.substr (0, dot);
    const bool hasObject = dot != std::string_view::npos && first != "in" && first != "out";
    s.object = hasObject ? std::string (first) : "";
    s.name = std::string (hasObject ? path.substr (dot + 1) : path);
}

Result<Statement> parseCall (std::string_view text, Statement s)
{
    const auto open = text.find ('(');
    const auto path = trimmed (text.substr (0, open));
    if (open == std::string_view::npos || ! isPath (path)) return Error { shown (text) + " is neither a call such as remove(i9) nor a change such as i9.gain = -1" };
    if (text.back() != ')') return Error { "there is something after the ) in " + shown (text) };

    const auto dot = path.find ('.');
    s.object = dot == std::string_view::npos ? "" : std::string (path.substr (0, dot));
    s.name = dsp::lowerCase (dot == std::string_view::npos ? path : path.substr (dot + 1));

    const auto inside = text.substr (open + 1, text.size() - open - 2);
    if (trimmed (inside).empty()) return s;

    const auto pieces = cut (inside, [&] (std::size_t i) { return inside[i] == ','; });
    if (! pieces) return pieces.error();

    for (auto piece : *pieces)
    {
        auto argument = parseArgument (piece);
        if (! argument) return Error { s.name + ": " + argument.error().message };
        s.arguments.push_back (std::move (*argument));
    }

    return s;
}

/** x7 i7@97 > i8@1 len=32 style='bass swap' */
Result<Statement> parseMix (std::string_view text, Statement s)
{
    s.kind = Statement::Kind::mix;
    const auto words = cut (text, [&] (std::size_t i) { return text[i] == ' ' || text[i] == '\t'; });
    if (! words) return words.error();

    std::vector<std::string_view> parts;
    std::copy_if (words->begin(), words->end(), std::back_inserter (parts), [] (auto w) { return ! w.empty(); });
    if (refNumber (parts.front(), 'x') != 0) { s.object = parts.front(); parts.erase (parts.begin()); }

    const auto place = [&] (std::string_view word, const char* ref, const char* bar)
    {
        const auto at = word.find ('@');
        if (at == std::string_view::npos || at == 0 || at + 1 == word.size()) return false;
        s.arguments.push_back ({ ref, std::string (word.substr (0, at)) });
        s.arguments.push_back ({ bar, std::string (word.substr (at + 1)) });
        return true;
    };

    if (parts.size() < 3 || parts[1] != ">" || ! place (parts[0], "from", "at") || ! place (parts[2], "to", "in"))
        return Error { "a mix is written as x7 i7@97 > i8@1 len=32 style='bass swap'" };

    for (std::size_t i = 3; i < parts.size(); ++i)
    {
        auto argument = parseArgument (parts[i]);
        if (! argument) return argument.error();
        if (argument->name.empty()) return Error { shown (parts[i]) + " needs a name, such as len=32 or style='bass swap'" };
        s.arguments.push_back (std::move (*argument));
    }

    return s;
}

Result<Statement> parseStatement (std::string_view text, int line)
{
    Statement s;
    s.line = line;

    const auto parts = cut (text, [&] (std::size_t i) { return text[i] == '='; });
    if (! parts) return parts.error();

    auto left = trimmed (parts->front());
    if (const auto gt = left.find ('>'); gt != std::string_view::npos && left.find ('@') != std::string_view::npos)
        return parseMix (text, s);
    if (parts->size() == 1)
        return parseCall (text, s);

    const auto right = trimmed (text.substr (parts->front().size() + 1));

    if (! left.empty() && (left.back() == '+' || left.back() == '-'))
    {
        s.operation = left.back();
        left = trimmed (left.substr (0, left.size() - 1));
    }

    if (! isPath (left)) return Error { "can't change " + shown (left) + "; write i9.gain = -1 or x7.out.bass = 0 17:off" };

    // a = add(...): the value is a call. A lane never has a bracket.
    if (const auto open = right.find ('('); open != std::string_view::npos && isPath (trimmed (right.substr (0, open))))
    {
        if (! isName (left) || s.operation != '=') return Error { "a result needs a plain name, not " + shown (left) };
        s.binding = left;
        return parseCall (right, s);
    }

    s.kind = Statement::Kind::assignment;
    setPath (s, left);
    auto value = parseValue (right);
    if (! value) return Error { value.error().message + " after " + std::string (left) };
    s.value = std::move (*value);
    return s;
}

/** Without a comment, which begins with a # after a space. */
std::string_view withoutComment (std::string_view line)
{
    char quote = 0;
    for (std::size_t i = 0; i < line.size(); ++i)
    {
        if (quote != 0)                     { if (line[i] == '\\') ++i; else if (line[i] == quote) quote = 0; }
        else if (isQuote (line[i]))         quote = line[i];
        else if (line[i] == '#' && (i == 0 || line[i - 1] == ' ' || line[i - 1] == '\t')) return line.substr (0, i);
    }

    return line;
}
}

Result<std::vector<Statement>> parseStatements (std::string_view script)
{
    std::vector<Statement> statements;
    std::vector<std::string> problems;
    int number = 0;

    while (! script.empty())
    {
        const auto end = script.find ('\n');
        const auto line = withoutComment (script.substr (0, end));
        script.remove_prefix (end == std::string_view::npos ? script.size() : end + 1);
        ++number;

        const auto fail = [&] (const Error& e) { problems.push_back ("line " + std::to_string (number) + ": " + e.message); };
        const auto pieces = cut (line, [&] (std::size_t i) { return line[i] == ';'; });
        if (! pieces) { fail (pieces.error()); continue; }

        for (auto piece : *pieces)
        {
            piece = trimmed (piece);
            if (piece.empty()) continue;
            auto statement = parseStatement (piece, number);
            if (statement) statements.push_back (std::move (*statement));
            else           fail (statement.error());
        }
    }

    if (! problems.empty()) return Error { joinProblems (problems) };
    return statements;
}

std::string onOneLine (std::string_view script)
{
    std::string text;
    while (! script.empty())
    {
        const auto end = std::min (script.find ('\n'), script.size());
        if (const auto line = trimmed (withoutComment (script.substr (0, end))); ! line.empty()) text += (text.empty() ? "" : "; ") + std::string (line);
        script.remove_prefix (std::min (end + 1, script.size()));
    }
    return text;
}

const std::string* Arguments::named (std::string_view name)
{
    for (std::size_t i = 0; i < given.size(); ++i)
        if (given[i].name == name) { used[i] = true; return &given[i].value; }
    return nullptr;
}

const std::string* Arguments::next (std::string_view name)
{
    if (const auto* found = named (name)) return found;

    for (std::size_t i = 0; i < given.size(); ++i)
        if (given[i].name.empty() && ! used[i]) { used[i] = true; return &given[i].value; }
    return nullptr;
}

Status Arguments::finish (std::string_view command, std::string_view known) const
{
    for (std::size_t i = 0; i < given.size(); ++i)
        if (! used[i])
            return Error { std::string (command) + " doesn't take " + shown (given[i].name.empty() ? given[i].value : given[i].name) + (known.empty() ? "" : "; it is " + std::string (known)) };
    return Ok {};
}

std::int64_t refNumber (std::string_view text, char letter)
{
    if (text.size() < 2 || text.front() != letter) return 0;
    std::int64_t number = 0;
    const auto [end, error] = std::from_chars (text.data() + 1, text.data() + text.size(), number);
    return error == std::errc() && end == text.data() + text.size() && number > 0 ? number : 0;
}

std::string nearestWord (std::string_view text, const std::vector<std::string>& words)
{
    const auto wanted = dsp::lowerCase (text.substr (0, 40));
    std::string best;
    std::size_t bestDistance = std::max<std::size_t> (2, wanted.size() / 3) + 1;

    for (auto& word : words)
    {
        if (wanted.size() >= 3 && (word.starts_with (wanted) || wanted.starts_with (word))) return word;

        std::vector<std::size_t> row (word.size() + 1);
        std::iota (row.begin(), row.end(), std::size_t { 0 });
        for (std::size_t i = 1; i <= wanted.size(); ++i)
        {
            auto diagonal = row[0];
            row[0] = i;
            for (std::size_t j = 1; j <= word.size(); ++j)
            {
                const auto changed = diagonal + (wanted[i - 1] == word[j - 1] ? 0u : 1u);
                diagonal = row[j];
                row[j] = std::min ({ row[j] + 1, row[j - 1] + 1, changed });
            }
        }

        if (row.back() < bestDistance) { bestDistance = row.back(); best = word; }
    }

    return best;
}

std::string joinProblems (const std::vector<std::string>& problems)
{
    constexpr std::size_t most = 8;
    std::string text;
    for (std::size_t i = 0; i < std::min (most, problems.size()); ++i) text += (i == 0 ? "" : "\n") + oneLine (problems[i], 500);
    if (problems.size() > most) text += "\nand " + std::to_string (problems.size() - most) + " more";
    return text;
}
}
