#include "Mp4Trim.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <string_view>

namespace spritz::analysis
{
namespace
{
struct Atom
{
    std::string name;
    std::int64_t start = 0, end = 0;        // of what is in it
};

class Reader
{
public:
    explicit Reader (InputFile& f) : file (f) {}

    std::string text (std::int64_t at, std::size_t length)
    {
        std::string bytes (length, 0);
        bytes.resize (file.seek (at) ? file.read (bytes.data(), length) : 0);
        return bytes;
    }

    std::int64_t number (std::int64_t at, std::size_t length)
    {
        std::uint64_t value = 0;
        for (const char c : text (at, length)) value = value << 8 | (unsigned char) c;
        return (std::int64_t) value;
    }

    std::vector<Atom> atomsIn (std::int64_t from, std::int64_t to)
    {
        std::vector<Atom> atoms;

        while (to - from >= 8 && atoms.size() < 10000)
        {
            auto length = number (from, 4);
            const std::int64_t head = length == 1 ? 16 : 8;
            if (length == 1) length = number (from + 8, 8);
            if (length == 0) length = to - from;
            if (length < head || length > to - from) break;
            atoms.push_back ({ text (from + 4, 4), from + head, from + length });
            from += length;
        }

        return atoms;
    }

    /** One after another, each within the one before. */
    std::optional<Atom> find (Atom in, std::initializer_list<std::string_view> path)
    {
        for (const auto name : path)
        {
            std::optional<Atom> found;
            for (const auto& atom : atomsIn (in.start, in.end))
                if (atom.name == name) { found = atom; break; }
            if (! found) return {};
            in = *found;
            if (name == "meta") in.start += 4;      // it has a version, unlike others that hold atoms
        }

        return in;
    }

private:
    InputFile& file;
};

/** Units per second of the track, which for sound is the sample rate. */
double scaleOf (Reader& reader, const Atom& track)
{
    const auto header = reader.find (track, { "mdia", "mdhd" });
    return header ? (double) reader.number (header->start + (reader.number (header->start, 1) == 1 ? 20 : 12), 4) : 0;
}

/** From the edit list of the track, which says at which sample of the medium it starts. */
double delayOf (Reader& reader, const Atom& track, double scale)
{
    const auto edits = reader.find (track, { "edts", "elst" });
    if (! edits || ! (scale > 0)) return 0;

    const bool isLong = reader.number (edits->start, 1) == 1;
    const auto count = reader.number (edits->start + 4, 4);

    for (std::int64_t i = 0; i < std::min<std::int64_t> (count, 8); ++i)
    {
        const auto at = edits->start + 8 + i * (isLong ? 20 : 12);
        const auto start = isLong ? reader.number (at + 8, 8) : (std::int64_t) (std::int32_t) reader.number (at + 4, 4);
        if (start >= 0) return (double) start / scale;     // -1 is a pause before the music
    }

    return 0;
}

/** " 00000000 00000840 000001C0 0000000000B5E400 ...": nothing, delay, padding and length, in frames. */
std::string itunesComment (Reader& reader, const Atom& movie)
{
    const auto list = reader.find (movie, { "udta", "meta", "ilst" });
    if (! list) return {};

    for (const auto& atom : reader.atomsIn (list->start, list->end))
    {
        if (atom.name != "----") continue;
        const auto name = reader.find (atom, { "name" }), data = reader.find (atom, { "data" });
        if (name && data && data->end - data->start < 1000 && reader.text (name->start + 4, 8) == "iTunSMPB")
            return reader.text (data->start + 8, (std::size_t) std::max<std::int64_t> (0, data->end - data->start - 8));
    }

    return {};
}

/** The part between spaces with this number. */
std::int64_t hexadecimal (const std::string& text, int index)
{
    const char* at = text.c_str();
    char* end = nullptr;
    for (;; at = end)
    {
        const auto value = std::strtoll (at, &end, 16);
        if (end == at) return 0;
        if (index-- == 0) return value;
    }
}
}

Mp4Trim Mp4Trim::of (InputFile& file)
{
    Reader reader (file);
    Mp4Trim trim;
    const auto movie = reader.find ({ {}, 0, file.size() }, { "moov" });
    if (! movie) return trim;

    double rate = 0;
    for (const auto& atom : reader.atomsIn (movie->start, movie->end))
    {
        const auto kind = atom.name == "trak" ? reader.find (atom, { "mdia", "hdlr" }) : std::nullopt;
        if (! kind || reader.text (kind->start + 8, 4) != "soun") continue;
        rate = scaleOf (reader, atom);
        trim.delay = delayOf (reader, atom, rate);
        break;
    }

    const auto comment = itunesComment (reader, *movie);
    trim.frames = std::max<std::int64_t> (0, hexadecimal (comment, 3));
    if (trim.delay <= 0 && rate > 0) trim.delay = (double) hexadecimal (comment, 1) / rate;
    if (! (trim.delay >= 0 && trim.delay < 1)) trim.delay = 0;       // an edit list can also cut a piece out of a film
    return trim;
}
}
