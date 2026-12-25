#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

//==============================================================================
// LlamaCrusher's visual identity: charcoal hardware, wool-cream type, terracotta and
// turquoise accents. Everything is drawn in code, so it stays sharp at any scale and
// needs no bitmap assets.
namespace llama::gui::theme
{

inline const juce::Colour background   { 0xff1c1f23 };
inline const juce::Colour backgroundHi { 0xff262a30 };
inline const juce::Colour panel        { 0xff2a2f36 };
inline const juce::Colour panelEdge    { 0xff3b424b };
inline const juce::Colour recess       { 0xff15171a };
inline const juce::Colour cream        { 0xffede3d1 };
inline const juce::Colour creamDim     { 0xff9c958a };
inline const juce::Colour terracotta   { 0xffd9653b };
inline const juce::Colour terracottaLo { 0xff9e4426 };
inline const juce::Colour turquoise    { 0xff3fb8af };
inline const juce::Colour turquoiseLo  { 0xff1f4f4c };
inline const juce::Colour lcd          { 0xff0f1a19 };
inline const juce::Colour lcdText      { 0xff7fe0d6 };

inline juce::Font labelFont (float height, bool bold = false)
{
    return juce::Font (juce::FontOptions (height, bold ? juce::Font::bold : juce::Font::plain));
}

inline juce::Font displayFont (float height)
{
    return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), height, juce::Font::plain));
}

} // namespace llama::gui::theme
