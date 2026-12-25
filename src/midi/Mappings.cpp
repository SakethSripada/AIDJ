#include "Mappings.h"
#include "BuiltIn.h"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <utility>

namespace spritz::midi
{
namespace
{
namespace fs = std::filesystem;
using Json = nlohmann::ordered_json;

fs::path pathOf (const std::string& utf8)       { return fs::path (std::u8string (utf8.begin(), utf8.end())); }

std::string utf8Of (const fs::path& p)
{
    const auto text = p.u8string();
    return { text.begin(), text.end() };
}

std::string lowered (std::string text)
{
    for (auto& c : text) c = (char) std::tolower ((unsigned char) c);
    return text;
}

/** A name that every system takes as a file's. */
std::string fileName (const std::string& name)
{
    std::string result;
    for (const char c : name)
        result += std::isalnum ((unsigned char) c) ? c : result.empty() || result.back() == '-' ? '\0' : '-';
    std::erase (result, '\0');
    while (! result.empty() && result.back() == '-') result.pop_back();
    return (result.empty() ? "controller" : result) + ".json";
}

/** How well the mapping fits: the length of what it knows about the name. */
std::size_t fit (const Mapping& m, const std::string& port)
{
    std::size_t best = 0;
    for (auto& p : m.ports)
        if (port.find (lowered (p)) != port.npos) best = std::max (best, p.size());
    return best;
}

void write (std::string& out, const Json& value, int depth, const std::string& key)
{
    const auto indent = [&out] (int d) { out += '\n' + std::string ((std::size_t) d * 2, ' '); };
    const bool isList = value.is_array();

    // Controls stay on a line, however long, so that they can be compared like the rows of a table.
    const bool isLongList = isList && ! value.empty() && value.dump().size() > 100 && (depth == 1 || value.front().is_object());
    const bool isOpen = (depth == 0 && value.is_object()) || isLongList || (isList && ! value.empty() && key == "controls")
                     || (value.is_object() && value.contains ("controls"));
    if (! isOpen)
    {
        if (! value.is_structured())
        {
            out += value.dump();
            return;
        }

        out += isList ? "[" : value.empty() ? "{" : "{ ";
        bool isFirst = true;
        for (auto& [k, v] : value.items())
        {
            if (! isFirst) out += ", ";
            isFirst = false;
            if (! isList) out += Json (k).dump() + ": ";
            write (out, v, depth + 1, "");
        }
        out += isList ? "]" : value.empty() ? "}" : " }";
        return;
    }

    out += isList ? '[' : '{';
    bool isFirst = true;
    for (auto& [k, v] : value.items())
    {
        if (! isFirst) out += ',';
        isFirst = false;
        indent (depth + 1);
        if (! isList) out += Json (k).dump() + ": ";
        write (out, v, depth + 1, isList ? "" : k);
    }
    indent (depth);
    out += isList ? ']' : '}';
}
}

std::string layOut (const std::string& json)
{
    std::string result;
    write (result, Json::parse (json), 0, "");
    return result + '\n';
}

Mappings::Mappings (std::string f) : folder (std::move (f))
{
    reload();
}

void Mappings::reload()
{
    const auto before = std::exchange (entries, {});
    failed.clear();

    const auto add = [&] (std::string json, const std::string& file, bool isOwn)
    {
        // One that is as it was stays the same object, and devices that use it needn't start anew.
        const auto same = std::find_if (before.begin(), before.end(), [&] (auto& e) { return e.json == json && e.isOwn == isOwn; });
        if (same != before.end())
        {
            std::erase_if (entries, [&] (auto& e) { return e.mapping->name == same->mapping->name; });
            entries.push_back (*same);
            return;
        }

        auto mapping = readMapping (json);
        if (! mapping)
        {
            failed.push_back (file + ": " + mapping.error().message);
            return;
        }

        // One that was changed takes the place of the one it came from.
        std::erase_if (entries, [&] (auto& e) { return e.mapping->name == mapping->name; });
        entries.push_back ({ std::move (json), std::make_shared<const Mapping> (std::move (*mapping)), isOwn });
    };

    for (auto& [name, json] : builtInMappings()) add (std::string (json), std::string (name), false);

    std::error_code error;
    std::vector<fs::path> files;
    if (! folder.empty())
        for (auto i = fs::directory_iterator (pathOf (folder), error); ! error && i != fs::directory_iterator(); i.increment (error))
            if (i->path().extension() == ".json") files.push_back (i->path());

    std::sort (files.begin(), files.end());
    for (auto& f : files)
    {
        std::ifstream in (f, std::ios::binary);
        std::ostringstream text;
        text << in.rdbuf();
        add (text.str(), utf8Of (f.filename()), true);
    }
}

const Mappings::Entry& Mappings::find (const std::string& portName) const
{
    const auto port = lowered (portName);
    const Entry* best = nullptr;
    std::size_t bestFit = 0;

    for (auto& e : entries)
    {
        if (best == nullptr && e.mapping->ports.empty()) best = &e;
        const auto f = fit (*e.mapping, port);
        if (f > bestFit || (f > 0 && f == bestFit && e.isOwn)) best = &e, bestFit = f;
    }
    return *best;
}

Status Mappings::save (const std::string& json)
{
    const auto mapping = readMapping (json);
    if (! mapping) return mapping.error();
    if (folder.empty()) return Error { "There is no folder for changed mappings." };

    std::error_code error;
    fs::create_directories (pathOf (folder), error);
    const auto file = pathOf (folder) / fileName (mapping->name);

    // Never leaves half a file behind.
    auto unfinished = file;
    unfinished += ".new";
    std::ofstream out (unfinished, std::ios::binary);
    out << layOut (json);
    out.close();
    if (out) fs::rename (unfinished, file, error);
    if (! out || error) return Error { "The mapping can't be written to " + utf8Of (file) + "." };

    reload();
    return Ok {};
}

Status Mappings::restore (const std::string& name)
{
    std::error_code error;
    fs::remove (pathOf (folder) / fileName (name), error);
    if (error) return Error { "The changed mapping can't be removed: " + error.message() };
    reload();
    return Ok {};
}

Result<std::string> withControl (const std::string& mappingJson, const std::string& controlJson, const std::string& portName)
{
    try
    {
        auto mapping = Json::parse (mappingJson);
        const auto control = Json::parse (controlJson);

        if (! mapping.contains ("ports") || mapping["ports"].empty())
        {
            mapping["name"] = portName;
            mapping["ports"] = { portName };
            mapping["tested"] = "Learned from the device.";
        }

        // Those written later count. An earlier line of the same kind would only pile up.
        auto& controls = mapping["controls"];
        for (auto i = controls.begin(); i != controls.end();)
            i = i->contains ("midi") && (*i)["midi"] == control["midi"] && i->value ("mode", "") == control.value ("mode", "") ? controls.erase (i) : i + 1;
        controls.push_back (control);

        const auto result = layOut (mapping.dump());
        if (const auto check = readMapping (result); ! check) return check.error();
        return result;
    }
    catch (const Json::exception& e)
    {
        return Error { std::string ("This can't be put into the mapping: ") + e.what() };
    }
}
}
