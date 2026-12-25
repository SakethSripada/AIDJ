#pragma once

#include "LibraryTestTools.h"
#include <flacfile.h>
#include <generalencapsulatedobjectframe.h>
#include <id3v2tag.h>
#include <map>
#include <mp4file.h>
#include <mpegfile.h>
#include <xiphcomment.h>

/** The smallest files that count as audio, with tags that hold a sample from a folder. */
namespace spritz::library::tests
{
inline TagLib::ByteVector sample (const std::string& folder, const std::string& name)
{
    const auto content = contentOf (dataFolder + "/serato-tags/" + folder + "/" + name);
    REQUIRE_FALSE (content.empty());
    return { content.data(), (unsigned) content.size() };
}

inline std::string number32 (std::uint32_t n)
{
    return { (char) (n >> 24), (char) (n >> 16), (char) (n >> 8), (char) n };
}

inline std::string mp3With (const TemporaryFolder& folder, const std::string& name, const std::string& samples)
{
    // Two frames of silence at 128 kbit/s and 44.1 kHz.
    auto frame = std::string ("\xff\xfb\x90\x00", 4) + std::string (413, '\0');
    const auto file = folder.write (name, frame + frame);

    TagLib::MPEG::File f (toPath (file).c_str(), false);
    for (const auto* tag : { "Serato Markers2", "Serato Markers_", "Serato BeatGrid" })
    {
        auto* object = new TagLib::ID3v2::GeneralEncapsulatedObjectFrame;          // the tag owns it
        object->setMimeType ("application/octet-stream");
        object->setDescription (tag);
        object->setObject (sample (samples, std::string (tag) + ".octet-stream"));
        f.ID3v2Tag (true)->addFrame (object);
    }
    REQUIRE (f.save (TagLib::MPEG::File::ID3v2));
    return file;
}

inline std::string flacWith (const TemporaryFolder& folder, const std::string& name, const std::string& samples)
{
    std::string info (34, '\0');
    info[0] = info[2] = 0x10;                       // blocks of 4096
    info[10] = 0x0a; info[11] = (char) 0xc4; info[12] = 0x42; info[13] = (char) 0xf0;                    // 44.1 kHz, stereo, 16 bits
    const auto file = folder.write (name, "fLaC" + number32 (0x80000022) + info + std::string ("\xff\xf8", 2) + std::string (64, '\0'));

    TagLib::FLAC::File f (toPath (file).c_str(), false);
    f.xiphComment (true)->addField ("SERATO_MARKERS_V2", TagLib::String (sample (samples, "Serato Markers2.octet-stream")));
    f.xiphComment (true)->addField ("SERATO_BEATGRID", TagLib::String (sample (samples, "Serato BeatGrid.octet-stream")));
    REQUIRE (f.save());
    return file;
}

inline std::string mp4With (const TemporaryFolder& folder, const std::string& name, const std::string& samples)
{
    const auto atom = [] (const std::string& type, const std::string& content) { return number32 ((std::uint32_t) content.size() + 8) + type + content; };
    const auto file = folder.write (name, atom ("ftyp", "M4A " + number32 (0) + "M4A ") + atom ("moov", atom ("mvhd", std::string (100, '\0'))) + atom ("mdat", "sound"));

    TagLib::MP4::File f (toPath (file).c_str(), false);
    f.tag()->setItem ("----:com.serato.dj:markersv2", TagLib::StringList (TagLib::String (sample (samples, "Serato Markers2.octet-stream"))));
    f.tag()->setItem ("----:com.serato.dj:beatgrid", TagLib::StringList (TagLib::String (sample (samples, "Serato BeatGrid.octet-stream"))));
    REQUIRE (f.save());
    return file;
}

inline std::string oggWith (const TemporaryFolder& folder, const std::string& name, const std::string& samples)
{
    const auto little = [] (std::uint32_t n) { return std::string { (char) n, (char) (n >> 8), (char) (n >> 16), (char) (n >> 24) }; };
    const auto page = [&] (int number, int flags, const std::string& packet)
    {
        std::string lengths (packet.size() / 255, '\xff');
        lengths += (char) (packet.size() % 255);
        return std::string ("OggS\0", 5) + (char) flags + std::string (8, '\0') + little (1) + little ((std::uint32_t) number) + little (0) + (char) lengths.size() + lengths + packet;
    };

    std::string comments = "\x03vorbis" + little (0) + little (2);
    for (const auto* tag : { "serato_markers2", "serato_beatgrid" })
    {
        const auto content = sample (samples, std::string (tag) + ".octet-stream");
        const auto field = std::string (tag) + "=" + std::string (content.data(), content.size());
        comments += little ((std::uint32_t) field.size()) + field;
    }

    const auto identification = "\x01vorbis" + little (0) + "\x02" + little (44100) + std::string (12, '\0') + "\xb8\x01";
    return folder.write (name, page (0, 2, identification) + page (1, 0, comments + "\x01") + page (2, 0, "\x05vorbis") + page (3, 4, "sound"));
}
}
