#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace spritz::mcp
{
/** The largest message either side accepts. Scripts have their own, lower limit. */
constexpr std::size_t maxMessageBytes = 1 << 20;

/** Cuts a stream of bytes into lines, which is how MCP separates messages. */
class LineReader
{
public:
    std::function<void (std::string_view)> onLine;
    std::function<void()> onTooLong;            // called once for a line that is skipped

    void push (std::string_view bytes);

    /** The stream ended: what is left is a line too. */
    void finish();

private:
    std::string partial;
    bool isSkipping = false;

    void append (std::string_view);
};
}
