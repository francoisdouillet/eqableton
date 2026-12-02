#pragma once

#include <vector>
#include "FilterDesign.h"

// FIR design for the Natural and Linear phase modes.
//
// The whole set of static bands is turned into one 2x2 stereo filter matrix, evaluated
// on an N-point frequency grid, in band order (like the zero-latency engine):
//   Stereo band   [[H, 0], [0, H]]
//   Left / Right  [[H, 0], [0, 1]] / [[1, 0], [0, H]]
//   Mid / Side    Mid: [[(H+1)/2, (H-1)/2], [(H-1)/2, (H+1)/2]], Side: same with H and 1 swapped
// so mixing L/R and M/S bands stays exact. H is the ANALOG prototype response:
//   Natural: the complex analog response (its magnitude AND its phase, i.e. how an analog
//            EQ sounds), sampled up to Nyquist without the bilinear "cramping"; zero latency.
//   Linear : only the analog magnitude, with zero phase; made causal by a delay of N/2
//            (the latency reported to the host). No phase shift at all.
// Output: outL = ll*inL + rl*inR ; outR = lr*inL + rr*inR.
namespace eq
{
struct FirBand
{
    int type = Bell;
    Slope slope = kSlope12;
    int mode = StereoBoth;
    double freq = 1000, gainDb = 0, q = 1;
};

struct FirKernels
{
    std::vector<float> ll, rl, lr, rr;
    bool cross = false;   // true when R affects L or L affects R (Mid/Side bands)
    int latency = 0;      // samples of delay built into the kernels
};

// N must be a power of two (FFT size = kernel length).
FirKernels designFir (const std::vector<FirBand>& bands, double sampleRate, int N, bool linearPhase);
} // namespace eq
