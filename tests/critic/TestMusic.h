#pragma once

#include "critic/Critic.h"
#include <map>
#include <mutex>
#include <string>
#include <vector>

/** The tracks of tools/music/generate.py, about which everything is known. */
namespace spritz::critic::test
{
/** Where the environment variable SPRITZ_TEST_MUSIC points to, or empty. */
std::string musicFolder();

class TestMusic : public TrackSource
{
public:
    /** Reads what is known about all tracks of a folder. Their sound is loaded when it is asked for. */
    explicit TestMusic (const std::string& folder);

    TrackRef find (TrackId) const override;
    TrackId id (const std::string& name) const;
    const std::vector<std::string>& names() const           { return all; }

    /** Another version of what is known, such as with a wrong grid. */
    void replace (TrackId, TrackAnalysis);

    AssetRef sound (TrackId) const;
    Sources sources() const;

    /** With their stems, unless a test wants to know what the critic does without. */
    bool withStems = true;

private:
    std::string folder;
    std::vector<std::string> all;
    std::vector<TrackRef> tracks;
    mutable std::mutex lock;
    mutable std::map<std::pair<TrackId, bool>, AssetRef> loaded;
    mutable std::vector<std::pair<TrackId, bool>> recent;
};
}
