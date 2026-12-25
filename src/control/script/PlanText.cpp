#include "PlanText.h"
#include "control/script/Foreign.h"
#include "control/script/MixPlaces.h"
#include "control/script/Values.h"
#include "dsp/core/Numbers.h"
#include "plan/Notation.h"
#include <cmath>

namespace spritz::control
{
using namespace plan;

namespace
{
std::string gainText (float gain)       { return gain == 0 ? "" : " gain" + printDecibels (gain); }
std::string keyText (int semitones)     { return semitones == 0 ? "" : " key" + std::string (semitones > 0 ? "+" : "") + std::to_string (semitones); }
std::string ratioText (double ratio)    { return ratio == 1 ? "" : ratio > 1 ? " beats=double" : " beats=half"; }

std::string laneLines (const std::vector<Lane>& lanes, const std::string& prefix)
{
    std::string text;
    for (auto& l : lanes) text += "\n" + prefix + print (l) + (l.isFromStyle ? "" : "   # by hand");
    return text;
}
}

std::string titleOf (const Track* track)
{
    if (track == nullptr) return "(not in the library)";
    return foreign (track->title.empty() ? "untitled" : track->title, 60) + (track->artist.empty() ? "" : " / " + foreign (track->artist, 40));
}

std::string mixLine (const Mix& m)
{
    return refOf ('x', m.id) + " " + refOf ('i', m.from) + "@" + printBar (m.atBar) + " > " + refOf ('i', m.to) + "@" + printBar (m.inBar)
             + " len=" + printBars (m.bars) + (m.bars > 0 ? " switch=" + printBar (m.switchBar) : "") + (m.style.empty() ? "" : " style='" + m.style + "'");
}

std::string mixText (const Mix& m)
{
    auto text = mixLine (m);
    if (m.tempo) text += "\ntempo = " + print (*m.tempo, *findLaneInfo ("tempo"));
    return text + laneLines (m.outLanes, "out.") + laneLines (m.inLanes, "in.");
}

std::string loopText (const Loop& l)    { return printBar (l.bar) + "x" + printBars (l.bars) + "x" + std::to_string (l.times); }

std::string itemDetails (const Item& i, const Track* track)
{
    const auto end = track != nullptr ? endBarOf (i, *track) : i.outBar;
    auto text = printBar (i.inBar) + ".." + (end > 0 ? printBar (end) : "end");
    for (auto& l : i.loops) text += " loop " + loopText (l);
    for (auto& s : i.skips) text += " skip " + printBar (s.fromBar) + ">" + printBar (s.toBar);
    text += keyText (i.semitones) + gainText (i.gainDb) + ratioText (i.tempoRatio) + (i.keyLock ? "" : " keylock=off");
    for (auto& l : i.lanes) text += " | " + print (l);
    return text;
}

std::string layerText (const Layer& l, const Track* track)
{
    return refOf ('l', l.id) + " " + refOf ('t', l.track) + " " + titleOf (track) + " " + layerDetails (l);
}

std::string layerDetails (const Layer& l)
{
    auto text = "over " + refOf ('i', l.over) + "@" + printBar (l.atBar)
                  + " in=" + printBar (l.inBar) + " len=" + printBars (l.bars) + " stems='" + printStems (l.stems) + "'"
                  + keyText (l.semitones) + gainText (l.gainDb) + ratioText (l.tempoRatio);
    for (auto& loop : l.loops) text += " loop " + loopText (loop);
    for (auto& lane : l.lanes) text += " | " + print (lane);
    return text;
}

std::string hitText (const Hit& h)
{
    return refOf ('h', h.id) + " " + foreign (h.sample, 60) + " over " + refOf ('i', h.over) + "@" + printBar (h.atBar) + (h.endsThere ? " ends there" : "") + gainText (h.gainDb);
}

std::string gestureText (const Gesture& g)
{
    auto text = refOf ('m', g.id) + " " + g.move + " over " + refOf ('i', g.over) + "@" + printBar (g.atBar) + " len=" + printBars (g.bars);
    if (g.amount != 1) text += " amount=" + std::to_string ((int) std::lround (g.amount * 100)) + "%";
    if (g.notes.empty()) return text;
    text += " notes='";
    for (std::size_t i = 0; i < g.notes.size(); ++i) text += (i > 0 ? " " : "") + dsp::printNumber (g.notes[i], 2);
    return text + "'";
}
}
