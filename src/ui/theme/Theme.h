#pragma once

#include <array>
#include <juce_gui_basics/juce_gui_basics.h>

/** The colors, sizes and spacing of the interface. Views use these names, never numbers of
    their own, and draw surfaces with Surface.h. */
namespace spritz::ui
{
/** A face from its top to its bottom. One light from above makes the top a little lighter. */
struct Shade
{
    juce::Colour top, bottom;

    Shade (juce::Colour flat) : top (flat), bottom (flat) {}
    Shade (juce::Colour t, juce::Colour b) : top (t), bottom (b) {}
    bool operator== (const Shade&) const = default;
};

namespace color
{
// Surfaces, dark to light.
inline const juce::Colour deep          { 0xff0b0c0d };     // waveforms, meters, rails
inline const juce::Colour ground        { 0xff121314 };     // the window behind the sheets, fields
inline const juce::Colour well          { 0xff121314 };
inline const juce::Colour wellHover     { 0xff1c1e20 };
inline const juce::Colour canvas        { 0xff17181a };     // the table, empty pads
inline const juce::Colour canvasOdd     { 0xff1a1b1d };     // every other row of it
inline const juce::Colour panel         { 0xff212326 };     // decks, mixer, tree
inline const juce::Colour grouped       { 0xff26282b };     // top bar, header of the table
inline const juce::Colour raised        { 0xff2c2f32 };     // a notice
inline const juce::Colour menu          { 0xff303336 };     // menus and whatever else floats
inline const juce::Colour row           { 0xff363a3e };     // selected
inline const juce::Colour rowHover      { 0xff232528 };

inline const juce::Colour control       { 0xff36393d };
inline const juce::Colour controlHover  { 0xff42464a };
inline const juce::Colour line          { 0xff303336 };
inline const juce::Colour outline       { 0xff3d4145 };
inline const juce::Colour outlineHover  { 0xff63686d };

// Light. Surface.h puts these where they belong.
inline const juce::Colour lightEdge     { 0x10ffffff };     // inside the top of what is raised
inline const juce::Colour shadeUnder    { 0x61000000 };     // below it
inline const juce::Colour sinkEdge      { 0x6b000000 };     // inside the top of what is sunk
inline const juce::Colour sinkLip       { 0x0cffffff };     // below it
inline const juce::Colour separator     { 0x12ffffff };     // between groups of a menu

inline const juce::Colour text          { 0xffe8e6e1 };
inline const juce::Colour text2         { 0xffb0b1b1 };
inline const juce::Colour text3         { 0xff8b8e91 };
inline const juce::Colour textOff       { 0xff5f6366 };     // disabled and empty only
inline const juce::Colour ink           { 0xff141516 };     // text on any colored or bone fill

inline const juce::Colour on            { 0xffece7db };     // anything active, and the hold of a hand
inline const juce::Colour playhead      { 0xfffffaf0 };
inline const juce::Colour agent         { 0xff2f9c80 };     // what an agent does or plans, and nothing else
inline const juce::Colour agentText     { 0xff5cc4a6 };
inline const juce::Colour agentDim      { 0xff17362f };
inline const juce::Colour record        { 0xffe5484d };
inline const juce::Colour warning       { 0xffe0a13c };

inline const juce::Colour meterLow      { 0xffa7b3a8 };
inline const juce::Colour meterMid      { 0xffe0a13c };
inline const juce::Colour meterHigh     { 0xffe5484d };
inline const juce::Colour thumb         { 0xff50555a };     // of scrollbars
inline const juce::Colour rail          { 0xff8f9391 };     // a rail up to its value

inline const juce::Colour waveLow       { 0xff3f74c9 };
inline const juce::Colour waveMid       { 0xffd08a35 };
inline const juce::Colour waveHigh      { 0xfff1ebdf };
inline const juce::Colour gridBeat      { 0xff1f2123 };
inline const juce::Colour gridBar       { 0xff3a3e42 };

/** How much is going on in a section: quiet, building, peak. */
inline const std::array<juce::Colour, 3> phrase { juce::Colour (0xff4b4f53), juce::Colour (0xff85898a), juce::Colour (0xffe6e1d5) };

/** By number of the deck. Told apart also by the color blind. */
inline const std::array<juce::Colour, 8> deck { juce::Colour (0xff3f8fe0), juce::Colour (0xffd9583f), juce::Colour (0xffe29ac6), juce::Colour (0xffd8b441),
                                                juce::Colour (0xff8bb84a), juce::Colour (0xffa07bd0), juce::Colour (0xff4fb0c0), juce::Colour (0xffb0b1b1) };

/** Of a hot cue that has none of its own. */
inline const std::array<juce::Colour, 8> cue { juce::Colour (0xff8bb84a), juce::Colour (0xffd8b441), juce::Colour (0xffd9583f), juce::Colour (0xff3f8fe0),
                                               juce::Colour (0xffa07bd0), juce::Colour (0xff4fb0c0), juce::Colour (0xffe29ac6), juce::Colour (0xffb0b1b1) };

/** The face of something that is on but can't be changed now, with ink on it. */
inline juce::Colour onButOff (juce::Colour active)      { return active.interpolatedWith (panel, 0.6f); }
}

namespace shade
{
inline const Shade face         { juce::Colour (0xff3a3d41), juce::Colour (0xff343639) };      // buttons
inline const Shade faceHover    { juce::Colour (0xff484c50), juce::Colour (0xff3f4347) };
inline const Shade facePress    { juce::Colour (0xff2a2c2f) };
inline const Shade faceOff      { juce::Colour (0xff2a2c2f) };                                  // disabled
inline const Shade onFace       { juce::Colour (0xfff2ede2), juce::Colour (0xffe6e0d3) };      // anything active, with ink on it

/** A colored face: 7 % toward white at the top, 6 % toward black at the bottom. */
inline Shade of (juce::Colour c)     { return { c.interpolatedWith (juce::Colours::white, 0.07f), c.interpolatedWith (juce::Colours::black, 0.06f) }; }
}

namespace size
{
inline constexpr int topBar = 40, setStrip = 56, setStripLow = 32, hintBar = 22, noticeBar = 28;
inline constexpr int controlHeight = 22, fieldHeight = 20, tableRow = 22;
inline constexpr int laneHeader = 64, deckEdge = 4, dragThreshold = 4;

/** Space: between sheets, the edge of a sheet to its content, and inside a group, between
    related controls and between groups. */
inline constexpr int gutter = 5, inset = 8, gap = 4, relatedGap = 8, groupGap = 16;

inline constexpr float radiusItem = 3.0f, radiusControl = 3.0f, radiusSheet = 2.0f, radiusMenu = 5.0f;
}
}
