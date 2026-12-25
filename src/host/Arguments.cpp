#include "Arguments.h"
#include "dsp/core/Numbers.h"
#include <algorithm>

namespace spritz::host
{
Result<double> Arguments::number (const std::string& name, double otherwise) const
{
    if (! has (name)) return otherwise;
    const auto value = dsp::readNumber (text (name));
    if (! value) return Error { "--" + name + " needs a number, not '" + text (name) + "'" };
    return (double) *value;
}

Result<Arguments> readArguments (std::span<char* const> given, const std::vector<std::string>& withValue, const std::vector<std::string>& alone)
{
    const auto isIn = [] (const std::vector<std::string>& list, const std::string& name) { return std::find (list.begin(), list.end(), name) != list.end(); };
    Arguments result;

    for (std::size_t i = 0; i < given.size(); ++i)
    {
        const std::string word = given[i];
        if (word == "--")
        {
            for (++i; i < given.size(); ++i) result.words.emplace_back (given[i]);
            break;
        }
        if (! word.starts_with ("--") && word != "-o") { result.words.push_back (word); continue; }

        const auto name = word == "-o" ? std::string ("out") : word.substr (2);
        if (isIn (alone, name)) { result.options[name] = ""; continue; }
        if (! isIn (withValue, name)) return Error { "there is no option " + word };
        if (i + 1 >= given.size()) return Error { word + " needs a value" };
        result.options[name] = given[++i];
    }

    return result;
}
}
