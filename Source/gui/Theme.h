#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Colours, ranges and small formatting helpers shared by the GUI components.
namespace theme
{
inline const juce::Colour kBg { 0xff111318 }, kPanel { 0xff1a1d24 }, kPlot { 0xff14171d }, kGrid { 0xff232731 },
                          kGridStrong { 0xff343a46 }, kText { 0xffaab3c0 }, kAccent { 0xff59c2ff };

// Frequency span of the EQ display
constexpr double fMin = 10.0, fMax = 30000.0;

inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

inline juce::String fmtFreq (double f)
{
    return f < 1000.0 ? juce::String (f, f < 100.0 ? 1 : 0) + " Hz"
                      : juce::String (f / 1000.0, f < 10000.0 ? 2 : 1) + " kHz";
}

inline juce::String fmtDb (double g) { return (g > 0 ? "+" : "") + juce::String (g, 1) + " dB"; }

inline juce::Colour bandColour (int b)
{
    return juce::Colour::fromHSV (std::fmod (0.58f + (float) b * 0.618034f, 1.0f), 0.6f, 1.0f, 1.0f);
}
} // namespace theme
