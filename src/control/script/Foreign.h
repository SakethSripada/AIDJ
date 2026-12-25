#pragma once

#include <string>
#include <string_view>

/** Text that strangers wrote, such as titles in files and requests from guests' phones, made harmless for a
    reply to a model: it can't begin a line, hide anything, or pass for words of this program. */
namespace spritz::control
{
/** On one line, in quotes. */
std::string foreign (std::string_view text, std::size_t longest = 80);

/** The same without quotes, for sentences of this program that may have such words in them. Those have single
    quotes afterwards, so that they can't end a text in double ones. */
std::string oneLine (std::string_view text, std::size_t longest = 300);

/** What an agent wrote, in single quotes, for a message that says what is wrong with it. */
std::string shown (std::string_view);
}
