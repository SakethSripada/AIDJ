#include "Mapping.h"
#include "Taper.h"
#include <algorithm>
#include <charconv>
#include <initializer_list>
#include <nlohmann/json.hpp>
#include <stdexcept>
#include <utility>

namespace spritz::midi
{
namespace
{
using Json = nlohmann::json;
using Words = std::map<std::string, std::string>;           // what {n} stands for

/** Thrown and caught within this file. */
struct Problem : std::runtime_error { using std::runtime_error::runtime_error; };

template <class T>
T orThrow (Result<T> r)
{
    if (! r) throw Problem (r.error().message);
    return std::move (*r);
}

/** A mistyped key would otherwise do nothing, silently. */
void allowOnly (const Json& object, std::initializer_list<std::string_view> keys)
{
    if (! object.is_object()) throw Problem ("this has to be an object in braces");

    for (auto& [key, value] : object.items())
        if (std::find (keys.begin(), keys.end(), key) == keys.end())
        {
            std::string all;
            for (auto& k : keys) all += (all.empty() ? "" : ", ") + std::string (k);
            throw Problem ("there is no \"" + key + "\" here. Possible are: " + all);
        }
}

std::string filled (std::string text, const Words& words)
{
    for (auto& [name, value] : words)
        for (std::size_t at; (at = text.find ("{" + name + "}")) != text.npos;)
            text.replace (at, name.size() + 2, value);

    if (const auto at = text.find ('{'); at != text.npos)
        throw Problem ("\"for\" doesn't say what " + text.substr (at, text.find ('}', at) - at + 1) + " is");
    return text;
}

/** The text of a key, or nothing. */
std::string text (const Json& object, const char* key, const Words& words = {})
{
    const auto found = object.find (key);
    if (found == object.end()) return {};
    if (! found->is_string()) throw Problem ("\"" + std::string (key) + "\" has to be text");
    return filled (found->get<std::string>(), words);
}

int whole (const Json& object, const char* key, int otherwise, int least, int most)
{
    const auto found = object.find (key);
    if (found == object.end()) return otherwise;
    if (! found->is_number_integer() || found->get<long long>() < least || found->get<long long>() > most)
        throw Problem ("\"" + std::string (key) + "\" has to be a whole number from " + std::to_string (least) + " to " + std::to_string (most));
    return found->get<int>();
}

/** "94 14..1B" is eight addresses. */
std::vector<Address> addresses (const std::string& text)
{
    const auto dots = text.find ("..");
    if (dots == text.npos) return { orThrow (readAddress (text)) };

    const auto first = orThrow (readAddress (text.substr (0, dots)));
    const auto last = orThrow (readBytes (text.substr (dots + 2)));
    if (last.size() != 1 || last[0] < first.number || last[0] > 127)
        throw Problem ("\"" + text + "\" has to go up to one more byte, such as \"94 14..1B\"");

    std::vector<Address> result;
    for (int n = first.number; n <= last[0]; ++n) result.push_back ({ first.status, (std::uint8_t) n });
    return result;
}

/** One action for each of `count` controls: a list, "hotCue 1..8", or the same for all. */
std::vector<Action> actions (const Json& object, const char* key, const Words& words, std::size_t count)
{
    const auto found = object.find (key);
    if (found == object.end()) return std::vector<Action> (count);

    std::vector<std::string> texts;
    if (found->is_array())
    {
        for (auto& t : *found)
            texts.push_back (t.is_string() ? filled (t.get<std::string>(), words) : throw Problem ("\"" + std::string (key) + "\" has to be a list of texts"));
        if (texts.size() != count)
            throw Problem ("\"" + std::string (key) + "\" lists " + std::to_string (texts.size()) + " actions for " + std::to_string (count) + " controls");
    }
    else
    {
        auto whatAll = text (object, key, words);
        const auto dots = whatAll.find ("..");
        const auto space = whatAll.rfind (' ', dots);

        if (dots == whatAll.npos || space == whatAll.npos)
            texts.assign (count, whatAll);
        else
        {
            int first = 0;
            std::from_chars (whatAll.data() + space + 1, whatAll.data() + dots, first);
            for (std::size_t i = 0; i < count; ++i) texts.push_back (whatAll.substr (0, space + 1) + std::to_string (first + (int) i));
            if (first < 1 || texts.back() != whatAll.substr (0, space + 1) + whatAll.substr (dots + 2))
                throw Problem ("\"" + whatAll + "\" doesn't fit " + std::to_string (count) + " controls");
        }
    }

    std::vector<Action> result;
    for (auto& t : texts) result.push_back (t.empty() ? Action {} : orThrow (readAction (t)));
    return result;
}

Place readPlace (const std::string& deck)
{
    if (deck.empty()) return {};
    if (deck == "left") return { Place::Kind::side, 0 };
    if (deck == "right") return { Place::Kind::side, 1 };
    if (deck.size() == 1 && deck[0] >= '1' && deck[0] <= '4') return { Place::Kind::fixed, deck[0] - '1' };
    throw Problem ("\"deck\" is \"" + deck + "\", but has to be \"left\", \"right\", or \"1\" to \"4\"");
}

bool needsDeck (const Action& a)
{
    switch (a.does)
    {
        case Does::value:
        case Does::toggle:
        case Does::hold:
        case Does::reset:       return ! a.param.isMaster();
        case Does::button:
        case Does::filter:
        case Does::tempo:
        case Does::tempoRange:
        case Does::wheel:
        case Does::wheelRim:
        case Does::wheelSearch:
        case Does::wheelTouch:
        case Does::toStart:
        case Does::load:
        case Does::eject:
        case Does::giveBack:
        case Does::otherDeck:
        case Does::level:
        case Does::progress:
        case Does::loaded:
        case Does::taken:       return true;
        default:                return false;
    }
}

Takeover readTakeover (const std::string& name)
{
    if (name == "pickup") return Takeover::pickup;
    if (name == "catchUp") return Takeover::catchUp;
    if (name == "jump") return Takeover::jump;
    throw Problem ("\"takeover\" is \"" + name + "\", but has to be pickup, catchUp or jump");
}

class Reader
{
public:
    Mapping read (const Json& top)
    {
        allowOnly (top, { "name", "ports", "source", "tested", "notes", "start", "stop", "keepAlive", "messagesPerSecond",
                          "ticksPerTurn", "takeover", "lamps", "colors", "modes", "controls" });

        m.name = text (top, "name");
        if (m.name.empty()) throw Problem ("the mapping needs a \"name\"");
        m.source = text (top, "source");
        m.tested = text (top, "tested");
        m.ports = texts (top, "ports");
        m.notes = texts (top, "notes");
        m.modes = texts (top, "modes");
        for (auto& t : texts (top, "start")) m.start.push_back (orThrow (readBytes (t)));
        for (auto& t : texts (top, "stop")) m.stop.push_back (orThrow (readBytes (t)));
        m.messagesPerSecond = whole (top, "messagesPerSecond", 1000, 20, 100000);
        m.ticksPerTurn = whole (top, "ticksPerTurn", 720, 1, 100000);
        if (top.contains ("takeover")) m.takeover = readTakeover (text (top, "takeover"));

        if (const auto k = top.find ("keepAlive"); k != top.end())
        {
            allowOnly (*k, { "midi", "seconds" });
            m.keepAlive = orThrow (readBytes (text (*k, "midi")));
            m.keepAliveSeconds = k->value ("seconds", 1.0);
            if (m.keepAliveSeconds < 0.05) throw Problem ("\"keepAlive\" has to be at least 0.05 seconds apart");
        }

        if (const auto l = top.find ("lamps"); l != top.end())
        {
            allowOnly (*l, { "on", "off", "dark" });
            usual.on = whole (*l, "on", 127, 0, 127);
            usual.off = whole (*l, "off", 0, 0, 127);
            m.dark = whole (*l, "dark", 0, 0, 127);
        }

        if (const auto c = top.find ("colors"); c != top.end())
        {
            if (! c->is_object()) throw Problem ("\"colors\" has to be an object such as { \"FF0000\": 5 }");
            for (auto& [hex, value] : c->items())
            {
                std::uint32_t color = 0;
                const auto end = hex.data() + hex.size();
                if (hex.size() != 6 || std::from_chars (hex.data(), end, color, 16).ptr != end)
                    throw Problem ("the color \"" + hex + "\" has to be six digits, such as FF8000");
                m.colors.emplace_back (color, whole (*c, hex.c_str(), 0, 0, 127));
            }
        }

        const auto controls = top.find ("controls");
        if (controls == top.end() || ! controls->is_array()) throw Problem ("the mapping needs a list of \"controls\"");
        readAll (*controls, {}, "");
        return std::move (m);
    }

private:
    static std::vector<std::string> texts (const Json& object, const char* key)
    {
        const auto found = object.find (key);
        if (found == object.end()) return {};
        if (found->is_string()) return { found->get<std::string>() };
        if (! found->is_array()) throw Problem ("\"" + std::string (key) + "\" has to be text or a list of texts");

        std::vector<std::string> result;
        for (auto& t : *found) result.push_back (t.is_string() ? t.get<std::string>() : throw Problem ("\"" + std::string (key) + "\" has to be a list of texts"));
        return result;
    }

    /** Controls, and groups that write several decks at once. */
    void readAll (const Json& list, const Words& words, const std::string& path)
    {
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            const auto& entry = list[i];
            const auto here = path + "control " + std::to_string (i + 1);

            if (entry.is_object() && entry.contains ("for"))
            {
                inPlace (here, [&] { allowOnly (entry, { "for", "controls" });
                                     if (! entry["for"].is_array() || ! entry.contains ("controls") || ! entry["controls"].is_array())
                                         throw Problem ("a group needs the lists \"for\" and \"controls\""); });

                for (auto& each : entry["for"])
                {
                    auto more = words;
                    inPlace (here, [&]
                    {
                        if (! each.is_object()) throw Problem ("\"for\" has to list objects such as { \"deck\": \"left\", \"n\": \"90\" }");
                        for (auto& [name, value] : each.items())
                            more[name] = value.is_string() ? value.get<std::string>() : throw Problem ("\"" + name + "\" in \"for\" has to be text");
                    });
                    readAll (entry["controls"], more, here + ", ");
                }
                continue;
            }

            inPlace (here + (entry.is_object() && entry.contains ("midi") && entry["midi"].is_string() ? " (" + entry["midi"].get<std::string>() + ")" : ""),
                     [&] { readOne (entry, words); });
        }
    }

    template <class Work>
    static void inPlace (const std::string& where, Work&& work)
    {
        try                         { work(); }
        catch (const Problem& p)    { throw Problem ("In " + where + ": " + p.what()); }
    }

    void readOne (const Json& entry, const Words& words)
    {
        allowOnly (entry, { "midi", "low", "shiftMidi", "shiftLow", "do", "shift", "deck", "mode", "as", "invert", "takeover", "amount", "ticksPerTurn", "lamp", "note" });

        const auto at = list (entry, "midi", words), low = list (entry, "low", words);
        const auto shifted = list (entry, "shiftMidi", words), shiftedLow = list (entry, "shiftLow", words);
        const bool isOnlyLamp = at.empty();
        if (isOnlyLamp && ! entry.contains ("lamp")) throw Problem ("a control needs \"midi\", or \"lamp\" if it only shows something");
        const auto count = isOnlyLamp ? std::size_t { 1 } : at.size();

        for (auto* others : { &low, &shifted, &shiftedLow })
            if (! others->empty() && others->size() != count) throw Problem ("all addresses have to be as many as in \"midi\"");

        const auto does = actions (entry, "do", words, count), withShift = actions (entry, "shift", words, count);

        for (std::size_t i = 0; i < count; ++i)
        {
            Control c;
            if (! at.empty())           c.at = at[i];
            if (! low.empty())          c.low = low[i];
            if (! shifted.empty())      c.shifted = shifted[i];
            if (! shiftedLow.empty())   c.shiftedLow = shiftedLow[i];
            c.action = does[i];
            c.shiftAction = withShift[i];

            const auto given = words.find ("deck");
            c.place = readPlace (entry.contains ("deck") ? text (entry, "deck", words) : given == words.end() ? "" : given->second);

            c.mode = entry.contains ("mode") ? modeNamed (text (entry, "mode", words)) : -1;
            c.isInverted = entry.value ("invert", false);
            if (entry.contains ("takeover")) c.takeover = readTakeover (text (entry, "takeover"));
            if (entry.contains ("amount"))
            {
                if (! entry["amount"].is_number()) throw Problem ("\"amount\" has to be a number");
                c.amount = entry["amount"].get<float>();
            }
            c.ticksPerTurn = whole (entry, "ticksPerTurn", 0, 1, 100000);

            if (! isOnlyLamp) setReading (c, text (entry, "as", words));
            for (auto* a : { &c.action, &c.shiftAction }) check (c, *a, isOnlyLamp);
            if (entry.contains ("lamp")) c.lamp = readLamp (entry["lamp"], c, words, i, count);

            if (! isOnlyLamp) replaceOlder (c);
            m.controls.push_back (std::move (c));
        }
    }

    static std::vector<Address> list (const Json& entry, const char* key, const Words& words)
    {
        const auto t = text (entry, key, words);
        return t.empty() ? std::vector<Address> {} : addresses (t);
    }

    int modeNamed (const std::string& name) const
    {
        const auto found = std::find (m.modes.begin(), m.modes.end(), name);
        if (found == m.modes.end()) throw Problem ("\"modes\" at the top doesn't list \"" + name + "\"");
        return (int) (found - m.modes.begin());
    }

    static void setReading (Control& c, const std::string& as)
    {
        const bool turns = suits (c.action, Suits::wheels) || c.action.does == Does::browse || c.action.does == Does::browseLists;

        if (as == "button")         c.reading = Reading::button;
        else if (as == "position")  c.reading = Reading::position;
        else if (as.empty())
            c.reading = c.at->isNote() ? Reading::button : turns ? Reading::steps : suits (c.action, Suits::knobs) ? Reading::position : Reading::button;
        else if (const auto e = findEncoding (as))
        {
            c.reading = Reading::steps;
            c.encoding = *e;
        }
        else throw Problem ("\"as\" is \"" + as + "\", but has to be button, position, twosComplement, offset64, signBit, onesComplement or onOff");

        if (c.low && c.reading != Reading::position) throw Problem ("only positions have a \"low\" half");
    }

    void check (const Control& c, const Action& a, bool isOnlyLamp) const
    {
        if (a.does == Does::nothing) return;
        const auto name = "\"" + textOf (a) + "\"";
        if (needsDeck (a) && c.place.kind == Place::Kind::none) throw Problem (name + " needs a \"deck\"");
        if (a.does == Does::otherDeck && c.place.kind != Place::Kind::side) throw Problem (name + " needs the deck \"left\" or \"right\"");
        if (a.does == Does::mode) modeNamed (a.mode);
        if (isOnlyLamp) throw Problem ("what only shows something has no \"do\". Put it into \"lamp\", as \"shows\"");

        const bool fits = c.reading == Reading::button     ? suits (a, Suits::buttons)
                        : c.reading == Reading::position   ? suits (a, Suits::knobs)
                                                           : suits (a, Suits::encoders);
        if (! fits)
            throw Problem (name + (c.reading == Reading::button ? " can't be done by a button" : c.reading == Reading::position
                                                                ? " can't be done by a knob with ends or a fader" : " can't be done by turning"));
    }

    Lamp readLamp (const Json& entry, const Control& c, const Words& words, std::size_t index, std::size_t count) const
    {
        auto lamp = usual;
        lamp.shows = c.action;
        for (auto& a : { c.at, c.shifted })
            if (a) lamp.at.push_back (*a);

        if (entry.is_boolean() && entry.get<bool>())
        {
            checkLamp (lamp, c);
            return lamp;
        }

        allowOnly (entry, { "midi", "shows", "on", "off", "set", "colored", "from", "to" });
        if (entry.contains ("midi"))
        {
            lamp.at.clear();
            for (auto& t : texts (entry, "midi"))
            {
                const auto all = addresses (filled (t, words));
                if (all.size() != count) throw Problem ("the lamp's addresses have to be as many as in \"midi\"");
                lamp.at.push_back (all[index]);
            }
        }

        if (entry.contains ("shows")) lamp.shows = actions (entry, "shows", words, count)[index];
        lamp.on = whole (entry, "on", lamp.on, 0, 127);
        lamp.off = whole (entry, "off", lamp.off, 0, 127);
        if (entry.contains ("set")) lamp.set = whole (entry, "set", 0, 0, 127);
        lamp.from = whole (entry, "from", lamp.off, 0, 127);
        lamp.to = whole (entry, "to", lamp.on, 0, 127);
        lamp.isColored = entry.value ("colored", false);
        if (lamp.isColored && m.colors.empty()) throw Problem ("\"colored\" needs \"colors\" at the top");
        checkLamp (lamp, c);
        return lamp;
    }

    void checkLamp (const Lamp& lamp, const Control& c) const
    {
        if (lamp.at.empty()) throw Problem ("the lamp needs \"midi\"");
        if (lamp.shows.does == Does::nothing) throw Problem ("the lamp needs \"shows\"");
        if (needsDeck (lamp.shows) && c.place.kind == Place::Kind::none) throw Problem ("the lamp needs a \"deck\"");
        if (lamp.shows.does == Does::mode) modeNamed (lamp.shows.mode);
    }

    /** What is written later counts, so that changing one control means adding one line at the end. */
    void replaceOlder (const Control& c)
    {
        std::erase_if (m.controls, [&] (const Control& old) { return old.at && old.at == c.at && (old.mode == c.mode || c.mode < 0); });

        for (auto& old : m.controls)
            for (auto* other : { &old.low, &old.shifted, &old.shiftedLow })
                if (*other == c.at && (old.mode == c.mode || c.mode < 0)) other->reset();
    }

    Mapping m;
    Lamp usual;
};
}

Result<Mapping> readMapping (std::string_view json)
{
    try
    {
        return Reader().read (Json::parse (json.begin(), json.end()));
    }
    catch (const Problem& p)            { return Error { p.what() }; }
    catch (const Json::exception& e)    { return Error { std::string ("The mapping isn't readable: ") + e.what() }; }
}
}
