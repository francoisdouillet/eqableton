#pragma once

#include <algorithm>
#include <cmath>
#include <string>

// Pure display helpers (no JUCE dependency) so they can be unit-tested.
namespace display
{
// Logarithmic frequency axis: maps [lo, hi] Hz onto [x0, x0 + width] pixels.
struct FreqAxis
{
    double lo = 10.0, hi = 30000.0;
    double x0 = 0.0, width = 1.0;

    double toX (double f) const    { return x0 + width * std::log (f / lo) / std::log (hi / lo); }
    double toFreq (double x) const { return lo * std::pow (hi / lo, (x - x0) / width); }

    // Zoom by `factor` (< 1 = zoom in) keeping the frequency under pixel x fixed,
    // clamped to [minF, maxF] and to a span of at least one octave.
    void zoomAround (double x, double factor, double minF, double maxF)
    {
        const double fc = toFreq (x);
        const double t = (x - x0) / width;
        double span = std::log (hi / lo) * factor;
        span = std::clamp (span, std::log (2.0), std::log (maxF / minF));
        double newLo = fc / std::exp (span * t);
        newLo = std::clamp (newLo, minF, maxF / std::exp (span));
        lo = newLo;
        hi = newLo * std::exp (span);
    }

    // Shift the view by `pixels` (positive = towards higher frequencies).
    void pan (double pixels, double minF, double maxF)
    {
        const double k = std::pow (hi / lo, pixels / width);
        double newLo = std::clamp (lo * k, minF, maxF / (hi / lo));
        hi = newLo * (hi / lo);
        lo = newLo;
    }
};

// MIDI note number (A4 = 440 Hz = 69), fractional.
inline double freqToMidi (double f) { return 69.0 + 12.0 * std::log2 (f / 440.0); }
inline double midiToFreq (double m) { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }

// Nearest equal-tempered note frequency.
inline double snapToNote (double f) { return midiToFreq (std::round (freqToMidi (f))); }

// "A4", "C#3", ... (sharps, middle C = C4)
inline std::string noteName (double f)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int m = (int) std::lround (freqToMidi (f));
    const int idx = ((m % 12) + 12) % 12;
    const int octave = (int) std::floor (m / 12.0) - 1;
    return std::string (names[idx]) + std::to_string (octave);
}

// Deviation from the nearest note, in cents (-50 .. +50).
inline int centsOff (double f)
{
    const double m = freqToMidi (f);
    return (int) std::lround ((m - std::round (m)) * 100.0);
}

inline bool isBlackKey (int midi)
{
    const int k = ((midi % 12) + 12) % 12;
    return k == 1 || k == 3 || k == 6 || k == 8 || k == 10;
}
} // namespace display
