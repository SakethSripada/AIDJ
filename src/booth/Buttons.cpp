#include "booth/Booth.h"
#include <algorithm>
#include <array>

namespace spritz::booth
{
namespace
{
struct Name { Button button; std::string_view text; };

constexpr std::array<Name, 36> names
{{
    { Button::play, "play" }, { Button::cue, "cue" }, { Button::sync, "sync" }, { Button::keyLock, "keyLock" }, { Button::slip, "slip" },
    { Button::quantize, "quantize" }, { Button::hotCue, "hotCue" }, { Button::clearHotCue, "clearHotCue" }, { Button::loop, "loop" },
    { Button::loopHalve, "loopHalve" }, { Button::loopDouble, "loopDouble" }, { Button::loopIn, "loopIn" }, { Button::loopOut, "loopOut" },
    { Button::reloop, "reloop" }, { Button::roll, "roll" }, { Button::jumpBack, "jumpBack" }, { Button::jumpForward, "jumpForward" },
    { Button::moveLoopBack, "moveLoopBack" }, { Button::moveLoopForward, "moveLoopForward" }, { Button::nudgeBack, "nudgeBack" },
    { Button::nudgeForward, "nudgeForward" }, { Button::bendDown, "bendDown" }, { Button::bendUp, "bendUp" }, { Button::keyDown, "keyDown" },
    { Button::keyUp, "keyUp" }, { Button::keySync, "keySync" }, { Button::keyReset, "keyReset" }, { Button::headphones, "headphones" },
    { Button::muteStem, "muteStem" }, { Button::soloStem, "soloStem" }, { Button::killLow, "killLow" }, { Button::killMid, "killMid" },
    { Button::killHigh, "killHigh" }, { Button::reverse, "reverse" }, { Button::brake, "brake" }, { Button::spinback, "spinback" }
}};
}

std::string_view nameOf (Button b)
{
    const auto found = std::find_if (names.begin(), names.end(), [b] (const Name& n) { return n.button == b; });
    return found != names.end() ? found->text : std::string_view {};
}

std::optional<Button> findButton (std::string_view text)
{
    const auto found = std::find_if (names.begin(), names.end(), [text] (const Name& n) { return n.text == text; });
    if (text.empty() || found == names.end()) return std::nullopt;
    return found->button;
}
}
