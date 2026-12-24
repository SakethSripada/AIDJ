#include "critic/checks/Checks.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include <algorithm>
#include <cmath>

namespace aidj::critic
{
namespace
{
std::string layerName (const Evidence& e)       { return "l" + std::to_string (e.scene.mix.to); }
std::string decibels (double x)                 { return (x > 0 ? "+" : "") + dsp::printNumber (x, 0); }

/** How much louder the layer is than what lies under it, where it is heard at all. */
std::optional<double> louderBy (const Evidence& e)
{
    const auto& h = e.heard;
    double layer = 0, below = 0;
    int beats = 0;

    for (int i = h.indexOf (0); i < h.indexOf (std::ceil (e.scene.end)); ++i)
    {
        const double x = h.in.heard[(std::size_t) i].loudness, y = h.out.heard[(std::size_t) i].loudness;
        if (toLufs (x) < -45 || toLufs (y) < -45) continue;
        layer += x;
        below += y;
        ++beats;
    }

    if (beats < 4) return {};
    return toDb (layer / below);
}
}

/** A voice lies a little under the music or on top of it. Much quieter it is lost, much louder it stands alone. */
Judgment balance (const Evidence& e)
{
    const auto louder = louderBy (e);
    if (! louder) return {};
    constexpr double quietest = -8, loudest = 5;
    const double beyond = std::max ({ 0.0, quietest - *louder, *louder - loudest });

    auto j = judged ("balance", Aspect::level, beyond, { 1, 7 });
    const auto size = dsp::printNumber (std::abs (*louder), 0) + " dB " + (*louder < 0 ? "quieter" : "louder") + " than the track below";
    j.finding.value = *louder;
    j.finding.endBar = e.scene.end / 4;
    j.finding.text = j.finding.level == Finding::Level::fine ? size : "it is " + size + (*louder < 0 ? ", so it is hardly heard" : ", which it drowns");
    return j;
}

std::string layerAdvice (const Evidence& e, const Finding& f)
{
    const auto& s = e.scene;
    const auto name = layerName (e), below = "i" + std::to_string (s.mix.from);
    const auto gain = [&] (double change) { return name + ".gain = " + decibels (std::round (s.in.item->gainDb + change)); };

    if (f.id == "vocal clash")      return "turn " + below + ".vocals off while it lasts, or lay it over a part where nobody sings";
    if (f.id == "bass clash")       return "take only some of its stems, such as stems='vocals', or " + name + ".low = -24";
    const auto* layer = s.plan.layer (s.mix.to);
    const bool isVoice = layer != nullptr && layer->stems == maskOf (Stem::vocals);
    if (f.id == "mud" && isVoice)   return gain (3) + ", or make room with a dip of 4 dB in " + below + ".mid while it sings";
    if (f.id == "mud")              return name + ".mid = -8, or fewer of its stems";
    if (f.id == "balance")          return gain (f.value < 0 ? -3 - f.value : -f.value);
    if (f.id == "clipping")         return gain (-3) + ", or " + below + ".gain lower";
    if (f.id == "stretch")          return "choose a track closer in tempo, or beats=half or double";
    if (f.id == "beat offset")      return "correct the grid of t" + std::to_string (s.in.item->track) + " or t" + std::to_string (s.out.item->track) + ", or take only stems='vocals'";
    if (f.id == "downbeat offset")  return "check where bar 1 of both tracks is, or move " + name + ".in by a beat, which is 0.25";

    if (f.id == "key clash")
    {
        const auto &a = s.out.analysis().key, &b = s.in.analysis().key;
        const auto shift = a && b ? shiftToMatch (b->transposed (s.in.item->semitones), a->transposed (s.out.item->semitones), 2) : std::nullopt;
        return shift && *shift != 0 ? name + ".key = " + decibels (s.in.item->semitones + *shift) : "lay it over a part with drums and no melody, or choose another track";
    }

    if (f.id == "voice cut")
        return f.startBar < s.end / 8 ? "begin where a line starts: move " + name + ".in and " + name + ".at together" : "end where a line does: change " + name + ".len";
    return f.advice;
}
}
