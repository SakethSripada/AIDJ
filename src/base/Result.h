#pragma once

#include <string>
#include <utility>
#include <variant>

namespace spritz
{
/** A problem worded for whoever made the request: what is wrong and how to put it right. */
struct Error
{
    std::string message;
};

/** Either a value or an Error. */
template <class T>
class [[nodiscard]] Result
{
public:
    Result (T value) : content (std::in_place_index<0>, std::move (value)) {}
    Result (Error error) : content (std::in_place_index<1>, std::move (error)) {}

    explicit operator bool() const          { return content.index() == 0; }

    T& operator*()                          { return std::get<0> (content); }
    const T& operator*() const              { return std::get<0> (content); }
    T* operator->()                         { return &std::get<0> (content); }
    const T* operator->() const             { return &std::get<0> (content); }
    const Error& error() const              { return std::get<1> (content); }

private:
    std::variant<T, Error> content;
};

struct Ok {};
using Status = Result<Ok>;
}
