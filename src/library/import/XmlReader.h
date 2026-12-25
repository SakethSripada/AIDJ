#pragma once

#include "base/Result.h"
#include <functional>
#include <string>
#include <string_view>

namespace spritz::library
{
/** Numbers in the files of other programs. What isn't one counts as `otherwise`. Whatever the system's language
    is, the decimal sign is a point. */
double toReal (std::string_view, double otherwise = 0);
int toInt (std::string_view, int otherwise = 0);

class Attributes
{
public:
    explicit Attributes (const char** given) : pairs (given) {}

    std::string_view operator() (std::string_view name) const;             // empty if there is none
    double real (std::string_view name) const                              { return toReal ((*this) (name)); }
    int integer (std::string_view name, int otherwise = 0) const           { return toInt ((*this) (name), otherwise); }

private:
    const char** pairs;
};

class XmlHandler
{
public:
    virtual ~XmlHandler() = default;
    virtual void start (std::string_view element, const Attributes&) = 0;
    virtual void end (std::string_view element) = 0;
};

/** Reads a file in pieces. Characters that XML doesn't allow, which some programs write all the same, become
    question marks. Fails at the first place that can't be understood; the handler keeps what it was given. */
Status readXml (const std::string& file, XmlHandler&, const std::function<bool (double)>& keepGoing = {});
}
