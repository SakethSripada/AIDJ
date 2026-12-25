#pragma once

#include "base/Result.h"
#include <map>
#include <span>
#include <string>
#include <vector>

namespace spritz::host
{
/** What stands on the command line: words, and options such as --seconds 30 or --fast. */
struct Arguments
{
    std::vector<std::string> words;
    std::map<std::string, std::string> options;

    bool has (const std::string& name) const                { return options.count (name) > 0; }
    std::string text (const std::string& name) const        { const auto found = options.find (name); return found == options.end() ? "" : found->second; }
    /** An error if it is there but no number. */
    Result<double> number (const std::string& name, double otherwise) const;
};

/** `withValue` and `alone` are the options that exist. An error names one that doesn't, or lacks its value. */
Result<Arguments> readArguments (std::span<char* const>, const std::vector<std::string>& withValue, const std::vector<std::string>& alone);
}
