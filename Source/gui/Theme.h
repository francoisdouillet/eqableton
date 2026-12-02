#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Colours, ranges and small formatting helpers shared by the GUI components.
//
// Design rule: colour = frequency. Like light through a prism, lows are red and highs are violet,
// everywhere (nodes, curve, spectrum, knobs of the selected band). The rest of the interface is
// neutral, lit by white, so that a hue always tells where you are in the sound.
namespace theme
{
inline const juce::Colour kBg { 0xff14131c }, kPanel { 0xff1d1c28 }, kPlot { 0xff0e0d15 }, kGrid { 0xff1c1b28 },
                          kGridStrong { 0xff353347 }, kText { 0xffb7b5c8 }, kAccent { 0xffeceaff },
                          kControl { 0xff302f41 }, kControlHot { 0xff414057 }, kInk { 0xff14131c };

// Frequency span of the EQ display
constexpr double fMin = 10.0, fMax = 30000.0;

inline juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

inline juce::String fmtFreq (double f)
{
    // (String (x, 0) would print every decimal)
    return f < 1000.0 ? (f < 100.0 ? juce::String (f, 1) : juce::String (juce::roundToInt (f))) + " Hz"
                      : juce::String (f / 1000.0, f < 10000.0 ? 2 : 1) + " kHz";
}

inline juce::String fmtDb (double g) { return (g > 0 ? "+" : "") + juce::String (g, 1) + " dB"; }

// The prism: colour of a frequency (log interpolation between fixed stops, 25 Hz - 18 kHz)
inline juce::Colour freqColour (double f)
{
    struct Stop { double f; juce::uint32 c; };
    static const Stop stops[] = { { 25.0, 0xffff4d62 }, { 90.0, 0xffff8b3d }, { 260.0, 0xffffd23f }, { 850.0, 0xff5fe57a },
                                  { 2600.0, 0xff2fd9e6 }, { 7500.0, 0xff6497ff }, { 18000.0, 0xffc07bff } };
    constexpr int n = (int) (sizeof (stops) / sizeof (stops[0]));
    if (f <= stops[0].f) return juce::Colour (stops[0].c);
    for (int i = 1; i < n; ++i)
        if (f < stops[i].f)
            return juce::Colour (stops[i - 1].c).interpolatedWith (juce::Colour (stops[i].c),
                                                                   (float) (std::log (f / stops[i - 1].f) / std::log (stops[i].f / stops[i - 1].f)));
    return juce::Colour (stops[n - 1].c);
}

// Named regions of the sound, with what each one does (shown above the graph)
struct Zone { double lo, hi; const char* name; const char* hint; };
inline const std::array<Zone, 6>& zones()
{
    static const std::array<Zone, 6> z { {
        { 20.0,   60.0,    "Sub",          "se ressent plus qu'il ne s'entend" },
        { 60.0,   250.0,   "Basses",       "corps, rondeur, punch" },
        { 250.0,  500.0,   "Bas-médiums",  "chaleur ; vite étouffé si trop chargé" },
        { 500.0,  2000.0,  "Médiums",      "présence des notes ; nasal si trop fort" },
        { 2000.0, 6000.0,  "Présence",     "attaque et clarté ; agressif si trop fort" },
        { 6000.0, 20000.0, "Brillance",    "air et éclat ; sifflantes" } } };
    return z;
}
} // namespace theme
