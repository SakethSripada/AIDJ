#pragma once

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

private:
    struct Entry { std::string file; AssetRef asset; bool isBroken = false; };

    const double sampleRate;
    std::mutex mutex;
    std::map<std::string, Entry, std::less<>> entries;
};
}
