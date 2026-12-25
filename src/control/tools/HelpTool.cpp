#include "control/tools/HelpTexts.h"
#include "control/tools/Tool.h"
#include "dsp/core/Numbers.h"
#include "mcp/protocol/ToolDefinitions.h"
#include "plan/Moves.h"
#include "plan/Notation.h"
#include "plan/Styles.h"
#include "plan/Words.h"
#include <algorithm>

namespace spritz::control
{
namespace
{
struct Table { const char* tool; std::span<const CommandHelp> commands; };

std::vector<Table> tables()
{
    return { { "edit", planCommands() }, { "live", liveCommands() }, { "session", sessionCommands() }, { "jobs", jobsCommands() } };
}

std::string line (const char* tool, const CommandHelp& c)
{
    return std::string (tool) + ": " + std::string (c.example) + "\n  " + std::string (c.description);
}

std::string valueRange (const engine::ParamInfo& info)
{
    using Unit = engine::ParamInfo::Unit;
    switch (info.unit)
    {
        case Unit::gain:        return "decibels up to " + plan::printValue (info.max, info) + ", or off";
        case Unit::toggle:      return "on or off";
        case Unit::mask:        return "stems, such as drums+vocals, or all";
        default:                return plan::printValue (info.min, info) + " to " + plan::printValue (info.max, info);
    }
}

std::string laneLine (std::string_view name, const engine::ParamInfo& info)
{
    return std::string (name) + ": " + valueRange (info) + ", usually " + plan::printValue (info.defaultValue, info)
             + (info.description.empty() ? "" : ". " + std::string (info.description));
}

std::string lanesText()
{
    std::string text = "Lanes move a value over time. In a mix: x7.out.low = 0 17:off, x7.in.vol = off 1-9:0~s, x7.tempo = 126 1-33:128, with bars from the start of the mix.\n"
                       "On an item: i8.vocals = 0 33:off 49:0, with bars from where it comes in, as heard. While a mix goes on, its lanes decide.\n"
                       "First value, then bar:value to jump at a bar, or from-to:value to glide. ~s starts and ends slowly, ~exp late. 17.3 is the third beat of bar 17.\n"
                       "x7.out.vocals = style gives a lane back to the style.\nlanes, with their usual values:";
    const auto all = engine::deckParameters();
    std::string settings;

    for (std::size_t i = 0; i < all.size(); ++i)
    {
        const auto name = std::string (plan::printedName ({ 0, (std::uint8_t) i }));
        if (name.find ('.') != std::string::npos) { settings += (settings.empty() ? "" : " ") + name; continue; }
        if (all[i].unit == engine::ParamInfo::Unit::toggle) continue;
        text += "\n " + name + " (" + valueRange (all[i]) + ", usually " + plan::printValue (all[i].defaultValue, all[i]) + ")";
    }

    for (const auto* name : { "loop", "shift", "platter", "tempo" })
        if (const auto* info = plan::findLaneInfo (name)) text += "\n " + std::string (name) + " (" + std::string (info->description) + ")";
    return text + "\nsettings of effects: " + settings + "\nhelp('echo.time') says more about one";
}

std::string stylesText()
{
    std::string text = "Styles write all lanes of a mix. x7.style = 'bass swap', or style= in mix(). A line you write yourself replaces that lane.";
    for (auto& s : plan::styles())
        text += "\n" + std::string (s.name) + ", " + dsp::printNumber (s.usualBars, 2) + " bars: " + std::string (s.description);
    return text;
}

std::string moveText (const plan::Move& m)
{
    return std::string (m.name) + ", " + (m.usualBars < 1 ? dsp::printNumber (m.usualBars * 4, 1) + " beat" : dsp::printNumber (m.usualBars, 1) + (m.usualBars == 1 ? " bar" : " bars")) + (m.needsStems ? ", needs stems" : "") + ": " + std::string (m.description);
}

std::string movesText()
{
    std::string text = "Moves are what DJs do by hand in the middle of a track. None costs time: when it is over, the track is where it would have been, and every control is back.\n"
                       "edit: perform('scratch', over=i8, at=33, len=1), or to=65 for one that is over at a bar. It gets a ref such as m12; m12.len = 2 changes it, remove(m12) takes it away.\n"
                       "live: perform(i8, 'scratch', at=beat). amount=60% makes filters and effects gentler.";
    for (auto& m : plan::moves()) text += "\n" + moveText (m);
    return text;
}

std::string styleText (const plan::Style& s)
{
    return std::string (s.name) + ": " + std::string (s.description) + "\nusually " + dsp::printNumber (s.usualBars, 2) + " bars, at least " + dsp::printNumber (s.shortestBars, 2)
             + (s.needsStems ? ". Needs stems" : "") + "\nedit: mix(i8, i9, len=" + dsp::printNumber (std::max (s.usualBars, 0.25), 2) + ", style='" + std::string (s.name)
             + "')\nplan('x8') then prints the lanes it wrote, and you can change them one by one";
}

/** Everything in which a word appears, for topics that are none. */
std::string search (const std::string& word)
{
    std::string text;
    int count = 0;
    const auto look = [&] (const std::string& entry)
    {
        if (count < 10 && dsp::lowerCase (entry).find (word) != std::string::npos) { text += (count++ == 0 ? "" : "\n") + entry; }
    };

    for (auto& t : tables()) for (auto& c : t.commands) look (line (t.tool, c));
    for (auto& m : plan::moves()) look (moveText (m));
    for (auto& s : plan::styles()) look (std::string (s.name) + ": " + std::string (s.description));
    const auto all = engine::deckParameters();
    for (std::size_t i = 0; i < all.size(); ++i) look (laneLine (plan::printedName ({ 0, (std::uint8_t) i }), all[i]));

    for (const auto body : { guideText(), metricsText() })
        for (std::string_view rest = body; ! rest.empty();)
        {
            const auto end = std::min (rest.find ('\n'), rest.size());
            look (std::string (dsp::trimmed (rest.substr (0, end))));
            rest.remove_prefix (std::min (end + 1, rest.size()));
        }
    return text;
}
}

ToolReply helpTool (const Call& c)
{
    auto topic = dsp::lowerCase (dsp::trimmed (c.text ("topic")));
    std::erase_if (topic, [] (char ch) { return ch == '(' || ch == ')'; });

    if (topic == "guide")                           return Answer { std::string (guideText()) };
    if (topic == "metrics")                         return Answer { std::string (metricsText()) };
    if (topic == "lanes" || topic == "lane")        return Answer { lanesText() };
    if (topic == "moves")                           return Answer { movesText() };
    if (topic == "styles")                          return Answer { stylesText() };

    std::string text;
    const auto add = [&text] (const std::string& more) { text += (text.empty() ? "" : "\n") + more; };

    for (auto& t : tables())
    {
        // "live" and the like are topics too, and so is each command, which may be in two tables.
        const bool isTool = topic == t.tool;
        for (auto& command : t.commands) if (isTool || topic == command.name) add (line (t.tool, command));
        if (isTool && topic == "edit") add ("Properties: i8.key = +1, i8.gain = -1.5, i8.out = 97, x7.at = 105, x7.len = 32, x7.switch = 17. Also help('lanes') and help('styles')");
    }

    if (! text.empty()) return Answer { text };
    if (const auto* tool = mcp::findTool (topic)) return Answer { (*tool)["description"].get<std::string>() };

    for (auto& s : plan::styles()) if (s.name == topic) return Answer { styleText (s) };
    if (const auto* move = plan::findMove (topic); move != nullptr && move->name == topic)
        return Answer { moveText (*move) + "\n" + dsp::printNumber (move->shortestBars, 3) + " to " + dsp::printNumber (move->longestBars, 3) + " bars. edit: perform('" + topic + "', over=i8, at=33)" };
    if (const auto* info = plan::findLaneInfo (topic)) return Answer { laneLine (plan::printedLaneName (topic), *info) };
    if (topic.size() > 2) text = search (topic);

    const std::string topics = "Topics: guide, lanes, styles, moves, metrics, edit, live, session, jobs, the name of a style, a lane or a command";
    if (text.empty()) return Answer { "nothing about " + foreign (topic, 40) + ". " + topics };
    return Answer { text };
}
}
