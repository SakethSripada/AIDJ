#include "SeratoTags.h"
#include "ImportedGrid.h"
#include "SeratoRecords.h"
#include "XmlReader.h"
#include "base/Text.h"
#include "library/Files.h"
#include <aifffile.h>
#include <algorithm>
#include <cctype>
#include <flacfile.h>
#include <generalencapsulatedobjectframe.h>
#include <id3v2tag.h>
#include <mp4file.h>
#include <mpegfile.h>
#include <vorbisfile.h>
#include <wavfile.h>
#include <xiphcomment.h>

namespace spritz::library
{
namespace
{
std::string_view viewOf (const TagLib::ByteVector& bytes)   { return { bytes.data(), bytes.size() }; }

struct Contents { std::string markers2, markers1, beatGrid; };

SeratoMarks marksOf (const Contents& contents)
{
    SeratoMarks marks;
    readMarkers2 (contents.markers2, marks);
    readMarkers1 (contents.markers1, marks);
    readBeatGrid (contents.beatGrid, marks);
    return marks;
}

SeratoMarks fromId3 (const TagLib::ID3v2::Tag* tag)
{
    Contents contents;
    if (tag == nullptr) return {};
    for (const auto* frame : tag->frameList ("GEOB"))
        if (const auto* object = dynamic_cast<const TagLib::ID3v2::GeneralEncapsulatedObjectFrame*> (frame))
        {
            const auto name = object->description().to8Bit();
            auto* content = name == "Serato Markers2" ? &contents.markers2 : name == "Serato Markers_" ? &contents.markers1
                          : name == "Serato BeatGrid" ? &contents.beatGrid : nullptr;
            if (content != nullptr) *content = viewOf (object->object());
        }
    return marksOf (contents);
}

/** FLAC and MP4 can hold only text, so the content is in base64, behind a type and the name of the tag. */
std::string unwrapped (const std::string& text)
{
    auto data = fromBase64 (text);
    constexpr std::string_view type ("application/octet-stream\0\0", 26);
    if (! data.starts_with (type)) return {};
    const auto end = data.find ('\0', type.size());
    return end != std::string::npos ? data.substr (end + 1) : std::string();
}

std::string field (const TagLib::Ogg::XiphComment* comments, const char* name)
{
    if (comments == nullptr || ! comments->contains (name)) return {};
    const auto& list = comments->fieldListMap()[name];
    return list.isEmpty() ? std::string() : list.front().to8Bit (true);
}

/** In MP4 the older tag has another layout, so only the newer one is read, which has everything as well. */
SeratoMarks fromMp4 (const TagLib::MP4::Tag* tag)
{
    if (tag == nullptr) return {};
    const auto item = [&] (const char* name) -> std::string
    {
        const auto found = tag->item (name);
        const auto list = found.toStringList();
        return list.isEmpty() ? std::string() : unwrapped (list.front().to8Bit (true));
    };
    return marksOf ({ item ("----:com.serato.dj:markersv2"), {}, item ("----:com.serato.dj:beatgrid") });
}

/** Ogg files have the markers with one wrapping less, and the grid as text: numbers and (seconds,tempo). */
SeratoMarks fromOgg (const TagLib::Ogg::XiphComment* comments)
{
    auto marks = marksOf ({ "\x01\x01" + field (comments, "SERATO_MARKERS2"), {}, {} });

    const auto grid = field (comments, "SERATO_BEATGRID");
    const auto open = grid.find ('('), comma = grid.find (',', std::min (open, grid.size()));
    if (comma == std::string::npos || grid.find ('(', comma) != std::string::npos) return marks;     // how several marks look isn't known

    const auto seconds = toReal (grid.substr (open + 1, comma - open - 1)), bpm = toReal (grid.substr (comma + 1, grid.find (')') - comma - 1));
    if (bpm >= 20 && bpm <= 999) marks.grid = gridFromMarks ({ { 0, seconds }, { 64, seconds + 64 * 60 / bpm } }, 4);
    return marks;
}
}

Result<SeratoMarks> readSeratoTags (const std::string& file)
{
    const auto path = toPath (file);
    auto kind = fromPath (path.extension());
    for (auto& c : kind) c = (char) std::tolower ((unsigned char) c);
    const auto name = path.c_str();
    const auto unreadable = [&] { return Error { "The tags of " + quoteText (file) + " can't be read." }; };

    if (kind == ".mp3")
    {
        TagLib::MPEG::File f (name, false);
        return f.isValid() ? Result<SeratoMarks> (fromId3 (f.ID3v2Tag())) : unreadable();
    }
    if (kind == ".aif" || kind == ".aiff")
    {
        TagLib::RIFF::AIFF::File f (name, false);
        return f.isValid() ? Result<SeratoMarks> (fromId3 (f.tag())) : unreadable();
    }
    if (kind == ".wav")
    {
        TagLib::RIFF::WAV::File f (name, false);
        return f.isValid() ? Result<SeratoMarks> (fromId3 (f.ID3v2Tag())) : unreadable();
    }
    if (kind == ".flac")
    {
        TagLib::FLAC::File f (name, false);
        if (! f.isValid()) return unreadable();
        const auto* comments = f.xiphComment();
        return marksOf ({ unwrapped (field (comments, "SERATO_MARKERS_V2")), {}, unwrapped (field (comments, "SERATO_BEATGRID")) });
    }
    if (kind == ".m4a" || kind == ".mp4")
    {
        TagLib::MP4::File f (name, false);
        return f.isValid() ? Result<SeratoMarks> (fromMp4 (f.tag())) : unreadable();
    }
    if (kind == ".ogg")
    {
        TagLib::Ogg::Vorbis::File f (name, false);
        return f.isValid() ? Result<SeratoMarks> (fromOgg (f.tag())) : unreadable();
    }
    return SeratoMarks {};
}
}
