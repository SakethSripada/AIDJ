#include "plan/Song.h"
#include "dsp/core/Numbers.h"

namespace spritz::plan
{
std::string songOf (const Track& t)
{
    auto title = dsp::lowerCase (t.title);
    title = std::string (dsp::trimmed (std::string_view (title).substr (0, title.find_first_of ("([", 1))));

    // Files without tags are called by their names, such as song-instrumental.
    for (const std::string_view version : { "instrumental", "acapella", "a cappella", "extended mix", "original mix", "extended", "radio edit", "club mix", "dub mix", "clean", "dirty" })
        if (title.ends_with (version))
        {
            const auto before = title.find_last_not_of (" -_", title.size() - version.size() - 1);
            if (title.size() == version.size() || before == std::string::npos || before + 1 + version.size() == title.size()) continue;
            title.resize (before + 1);
            break;
        }

    return title.empty() ? title : dsp::lowerCase (t.artist) + '\n' + title;
}
}
