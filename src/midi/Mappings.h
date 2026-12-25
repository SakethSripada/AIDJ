#pragma once

#include "Mapping.h"
#include <memory>
#include <string>
#include <vector>

/** The mappings that come with the program, and those that people have changed or written, one file each. */
namespace spritz::midi
{
class Mappings
{
public:
    /** The folder is where changed mappings are kept, in UTF-8. It is made when the first one is saved. */
    explicit Mappings (std::string folder);

    struct Entry
    {
        std::string json;
        std::shared_ptr<const Mapping> mapping;
        bool isOwn = false;                     // from the folder
    };

    /** For a port with this name. Own ones come before those of the program, and longer names before shorter ones.
        The generic mapping fits every port. */
    const Entry& find (const std::string& portName) const;
    const std::vector<Entry>& all() const       { return entries; }
    /** Files that couldn't be read, and why. */
    const std::vector<std::string>& problems() const    { return failed; }

    void reload();
    /** Writes it, and has it from now on instead of the one with the same name. */
    Status save (const std::string& json);
    /** Forgets what was changed about the mapping with this name. */
    Status restore (const std::string& name);

private:
    std::string folder;
    std::vector<Entry> entries;
    std::vector<std::string> failed;
};

/** Adds a control, or puts it in the place of the one with the same address. The rest stays as it is. A mapping of the
    generic kind becomes one of its own for the port. */
Result<std::string> withControl (const std::string& mappingJson, const std::string& controlJson, const std::string& portName);

/** JSON with a line for each control. */
std::string layOut (const std::string& json);
}
