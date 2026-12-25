#pragma once

#include "library/Library.h"
#include <array>
#include <map>
#include <mutex>
#include <unordered_map>

/** The whole library in memory, which is what makes reading fast. The database is only read when it is opened. */
namespace spritz::library
{
/** What words are searched in, in the order they are kept in an entry. */
enum class Field : std::uint8_t { title, artist, album, genre, label, comment, tags, file };
inline constexpr std::size_t numFields = 8;

/** A track, and what search needs of it close together. */
struct Entry
{
    TrackRef track;
    /** Whether the cues from another program have been compared with the beats that were found here. */
    bool cuesAreAligned = false;

    std::string text;                           // all fields, folded, each on its own line
    std::array<std::uint32_t, numFields> ends {};
    float bpm = 0, energy = 0;                  // 0: not known
    float vocals = -1;                          // the part of the track that is sung, -1: not known
    std::optional<Key> key;

    Entry() = default;
    explicit Entry (TrackRef, bool cuesAreAligned = false);
    std::string_view field (Field) const;
};

struct CrateEntry
{
    Crate crate;
    std::vector<TrackId> tracks;                // empty for folders and smart crates
};

class Catalog
{
public:
    void put (Entry);                           // new, or in place of the one with the same id
    void remove (TrackId);
    void reserve (std::size_t);

    const Entry* find (TrackId) const;
    const Entry* findPath (const std::string& path) const;
    const std::vector<Entry>& entries() const   { return all; }
    std::optional<std::uint32_t> indexOf (TrackId) const;

    std::map<CrateId, CrateEntry> crates;

    /** The place of each entry in alphabetical order. Kept until a text changes. Any reader may call it. */
    std::shared_ptr<const std::vector<std::uint32_t>> alphabet (Field) const;

private:
    void forgetPath (const Track&);

    std::vector<Entry> all;
    std::unordered_map<TrackId, std::uint32_t> places;
    std::unordered_map<std::string, TrackId> paths;

    mutable std::mutex alphabetLock;
    mutable std::array<std::shared_ptr<const std::vector<std::uint32_t>>, numFields> alphabets;
};
}
