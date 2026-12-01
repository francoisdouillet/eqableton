#pragma once

#include <vector>
#include "FilterDesign.h"

// EQ Sketch: turns a hand-drawn target curve into a small set of real EQ bands.
//
// The target is given on a logarithmic frequency grid (12 points per octave,
// 20 Hz - 20 kHz). The fit is greedy and deliberately conservative:
//  1. the drawing is smoothed (hand jitter must not create bands);
//  2. bands are added one at a time where the remaining error is largest
//     (a bell around the biggest deviation, or a shelf when the deviation reaches an edge),
//     each candidate's gain chosen by least squares; the best candidate is kept;
//  3. after each addition every band's gain is re-fitted (coordinate descent);
//  4. it stops when every point is within 1 dB, when a new band would improve the fit by
//     less than 5 %, or at maxBands (fewer, meaningful bands rather than tiny corrections);
//  5. Q is limited (no narrow ringing peaks), gains stay within the drawn range (+/- 3 dB),
//     and bands that end up below 0.25 dB are removed.
namespace eq
{
struct SketchBand
{
    int type = Bell;
    double freq = 1000, gainDb = 0, q = 1;
};

struct SketchGrid
{
    static constexpr int perOctave = 12;
    static constexpr double fLo = 20.0;
    static constexpr int size = 120 + 1;   // 10 octaves
    static double freqAt (int i) { return fLo * std::pow (2.0, i / (double) perOctave); }
    static double indexOf (double f) { return std::log2 (f / fLo) * perOctave; }
};

// Response (dB) of a set of sketch bands at frequency f (analog prototypes).
double sketchResponseDb (const std::vector<SketchBand>& bands, double f);

// targetDb.size() must be SketchGrid::size.
std::vector<SketchBand> fitSketch (const std::vector<double>& targetDb, int maxBands, double maxQ = 6.0);
} // namespace eq
