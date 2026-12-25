#include "CardSettings.h"
#include <juce_core/juce_core.h>

namespace spritz::devices
{
namespace
{
juce::String toJuce (const std::string& s)      { return juce::String::fromUTF8 (s.data(), (int) s.size()); }
}

std::string CardSettings::toText() const
{
    auto* o = new juce::DynamicObject();
    const juce::var json (o);
    o->setProperty ("driver", toJuce (driver));
    o->setProperty ("output", toJuce (output));
    o->setProperty ("rate", rate);
    o->setProperty ("buffer", buffer);
    o->setProperty ("master", master);
    o->setProperty ("cue", cue);
    o->setProperty ("booth", booth);
    o->setProperty ("split", split);
    o->setProperty ("headphones", toJuce (headphones));
    o->setProperty ("headphonesPair", headphonesPair);
    o->setProperty ("mic", toJuce (mic));
    o->setProperty ("micChannel", micChannel);
    o->setProperty ("micIsStereo", micIsStereo);
    return juce::JSON::toString (json, true).toStdString();
}

CardSettings CardSettings::fromText (const std::string& text)
{
    CardSettings s;
    const auto json = juce::JSON::parse (toJuce (text));
    if (! json.isObject()) return s;

    s.driver = json["driver"].toString().toStdString();
    s.output = json["output"].toString().toStdString();
    s.rate = json.getProperty ("rate", s.rate);
    s.buffer = json.getProperty ("buffer", s.buffer);
    s.master = juce::jmax (0, (int) json.getProperty ("master", s.master));
    s.cue = json.getProperty ("cue", s.cue);
    s.booth = json.getProperty ("booth", s.booth);
    s.split = json.getProperty ("split", s.split);
    s.headphones = json["headphones"].toString().toStdString();
    s.headphonesPair = juce::jmax (0, (int) json.getProperty ("headphonesPair", s.headphonesPair));
    s.mic = json["mic"].toString().toStdString();
    s.micChannel = juce::jmax (0, (int) json.getProperty ("micChannel", s.micChannel));
    s.micIsStereo = json.getProperty ("micIsStereo", s.micIsStereo);
    return s;
}
}
