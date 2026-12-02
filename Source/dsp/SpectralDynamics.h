#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <vector>
#include "FilterDesign.h"

// Spectral dynamics: inside a band, only the frequencies that exceed the threshold are
// reduced (or boosted); quieter neighbouring frequencies are left untouched.
//
// Method: STFT, 2048-point frames, hop 512 (75 % overlap), sqrt-Hann analysis and synthesis
// windows (perfect reconstruction: with no gain change the output is the input delayed by
// exactly `latency()` samples).
//  - each frequency bin's level (dBFS, sine-calibrated; louder of L/R, or of the sidechain)
//    is followed by an envelope with the band's attack / release, per band;
//  - the band's region weights each bin (smooth bell around the band, or shelf-like side
//    for shelves / tilt; manual detector filter when set);
//  - gain(bin) = weight * sign(range) * min(|range|, overshoot * intensity);
//  - gains of all spectral bands are summed, smoothed across neighbouring bins
//    (avoids "musical noise") and applied identically to both channels.
// Real-time safe after prepare(): no allocation in process().
namespace eq
{
class SpectralDynamics
{
public:
    static constexpr int order = 11, N = 1 << order, hop = N / 4, bins = N / 2 + 1;
    static constexpr int maxBands = 24, displayPoints = 128;

    struct Band
    {
        bool active = false;
        int type = Bell;
        double freq = 1000, q = 1;
        double rangeDb = -6, thresholdDb = -30, attackMs = 5, releaseMs = 80, intensity = 1;
        bool external = false;   // detect on the sidechain instead of the track
    };

    void prepare (double sampleRate);
    void reset();
    static constexpr int latency() { return N; }

    // In place. r == nullptr for mono. scL / scR may be nullptr (no sidechain connected).
    void process (float* l, float* r, const float* scL, const float* scR, int n, const std::array<Band, maxBands>& bands);

    // Current gain change (dB) on a log grid of displayPoints between 20 Hz and 20 kHz, for the GUI.
    std::array<std::atomic<float>, displayPoints> displayGainDb {};
    static double displayFreq (int i) { return 20.0 * std::pow (1000.0, i / (double) (displayPoints - 1)); }

    // Loudest level (dBFS) each band reads inside its region, for the threshold (-200 = none)
    std::array<std::atomic<float>, maxBands> levelDb {};

private:
    void processFrame (const std::array<Band, maxBands>& bands);
    double weight (const Band& b, double f) const;

    double sr = 48000.0;
    juce::dsp::FFT fft { order };
    std::vector<float> window, inL, inR, inSc, outL, outR, fbL, fbR, fbSc;   // rings, accumulators, FFT buffers
    std::vector<double> level, levelSc, gainDb, smoothDb;
    std::array<std::vector<float>, maxBands> env;     // per band, per bin envelope (dB)
    int writePos = 0, hopCount = 0, outPos = 0;
    bool stereo = true, haveSc = false;
};
} // namespace eq
