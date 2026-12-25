#pragma once

#include "base/Result.h"
#include "media/PcmAsset.h"
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

namespace spritz::session
{
/** One-shot sounds by name, which is that of the file without its ending. Each is read when it is first used. */
class SampleBank
{
public:
    SampleBank (const std::string& folder, double sampleRate);

    /** Null if there is none. Not from the audio thread. */
    AssetRef find (std::string_view name);
    std::vector<std::string> names() const;
    bool has (std::string_view name) const      { return entries.contains (name); }
    /** How many beats a sound that has a tempo lasts, from the index beside the sounds, or 0. */
    double beatsOf (std::string_view name) const;
    /** A sound of the bank by its name, or any file by its whole path, which isn't kept here. */
    Result<AssetRef> open (const std::string& nameOrPath);

private:
    struct Entry { std::string file; AssetRef asset; bool isBroken = false; double beats = 0; };

    const double sampleRate;
    std::mutex mutex;
    std::map<std::string, Entry, std::less<>> entries;      // which there are never changes

    void readIndex (const std::string& folder);
};
}
