#include "InputFile.h"
#include "analysis/Analyzer.h"
#include "base/Text.h"
#include <cctype>
#include <charconv>
#include <cmath>
#include <fileref.h>
#include <tpropertymap.h>
#include <tvariant.h>

namespace spritz::analysis
{
namespace
{
/** Of several values, such as two artists, all; and none twice. */
std::string textOf (const TagLib::PropertyMap& properties, std::initializer_list<const char*> names)
{
    for (const auto* name : names)
    {
        TagLib::StringList values;
        for (const auto& value : properties.value (name))
            if (const auto text = value.stripWhiteSpace(); ! text.isEmpty() && ! values.contains (text)) values.append (text);
        if (! values.isEmpty()) return values.toString (", ").to8Bit (true);
    }

    return {};
}

/** The number a text starts with. Some programs write "128,00". Not strtod, which obeys the language of
    the system, nor from_chars for floating point, which Apple's library got late. */
double numberIn (const std::string& text)
{
    double value = 0, place = 0;

    for (const char c : text)
    {
        if (std::isdigit ((unsigned char) c))
        {
            value = place > 0 ? value + place * (c - '0') : value * 10 + (c - '0');
            place /= 10;
        }
        else if ((c == '.' || c == ',') && place == 0)
            place = 0.1;
        else
            break;
    }

    return value;
}

/** From dates such as 1999, 1999-12-31 and 31/12/1999. */
int yearIn (const std::string& date)
{
    for (std::size_t i = 0; i < date.size();)
    {
        const auto end = std::min (date.find_first_not_of ("0123456789", i), date.size());
        int year = 0;
        std::from_chars (date.data() + i, date.data() + end, year);
        if (end - i == 4 && year >= 1000) return year;
        i = end + 1;
    }

    return 0;
}

/** The front cover, or else the first picture there is. */
std::vector<unsigned char> pictureOf (const TagLib::FileRef& file)
{
    TagLib::ByteVector best;

    for (const auto& picture : file.complexProperties ("PICTURE"))
    {
        const auto data = picture.value ("data").toByteVector();
        const bool isFront = picture.value ("pictureType").toString() == "Front Cover";
        if (! data.isEmpty() && (best.isEmpty() || isFront)) best = data;
        if (isFront && ! best.isEmpty()) break;
    }

    return { best.begin(), best.end() };
}
}

Result<TagData> readTags (const std::string& name)
{
    const auto path = toPath (name);
    const TagLib::FileRef file (path.c_str(), true, TagLib::AudioProperties::Average);
    if (file.isNull() || ! file.file()->isValid())
        return Error { "The tags of " + quoteText (name) + " can't be read." };

    const auto properties = file.properties();
    TagData tags;
    tags.title = textOf (properties, { "TITLE" });
    tags.artist = textOf (properties, { "ARTIST", "ALBUMARTIST" });
    tags.album = textOf (properties, { "ALBUM" });
    tags.genre = textOf (properties, { "GENRE" });
    tags.comment = textOf (properties, { "COMMENT", "DESCRIPTION" });
    tags.label = textOf (properties, { "LABEL", "ORGANIZATION", "PUBLISHER" });
    tags.key = textOf (properties, { "INITIALKEY", "KEY" });
    tags.year = yearIn (textOf (properties, { "DATE", "YEAR", "RELEASEDATE", "ORIGINALDATE" }));
    tags.bpm = numberIn (textOf (properties, { "BPM", "TEMPO" }));
    if (tags.bpm < 20 || tags.bpm > 999) tags.bpm = 0;
    if (const auto* sound = file.audioProperties(); sound != nullptr) tags.seconds = sound->lengthInMilliseconds() / 1000.0;
    tags.picture = pictureOf (file);
    return tags;
}
}
