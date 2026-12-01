#pragma once

#include <juce_dsp/juce_dsp.h>
#include <vector>
#include "EQSketch.h"

// EQ Match: long-term average spectra of a reference and of the current sound, and the
// correction curve that brings the current sound's tonal balance closer to the reference.
// It matches the average balance of frequencies only, not the timbre or dynamics.
namespace eq
{
// Average power spectrum over a long time (8192-point FFT, Hann, 50 % overlap),
// read out on the EQ Sketch grid (12 points per octave, 20 Hz - 20 kHz) with
// 1/3-octave smoothing. Runs on the GUI thread.
class SpectrumAverager
{
public:
    static constexpr int order = 13, size = 1 << order, hop = size / 2;

    SpectrumAverager();
    void reset();
    void push (const float* data, int n);
    int frames() const { return frameCount; }
    double seconds (double sampleRate) const { return frameCount * (double) hop / sampleRate; }
    std::vector<double> gridDb (double sampleRate) const;   // SketchGrid::size values

private:
    void analyse();
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann, true };
    std::vector<float> buf = std::vector<float> (size, 0.0f), work = std::vector<float> (size * 2, 0.0f);
    std::vector<double> powerSum = std::vector<double> (size / 2 + 1, 0.0);
    int fill = 0, frameCount = 0;
};

// Correction (dB per grid point) = reference - source, with:
//  - the overall level difference removed (balance, not loudness),
//  - points where either spectrum is 70 dB below its own maximum ignored (noise / silence),
//  - fades to 0 below 40 Hz and above 16 kHz (unreliable extremes),
//  - limited to +/- maxDb, then scaled by amount (0..1).
std::vector<double> matchCorrection (const std::vector<double>& refDb, const std::vector<double>& srcDb,
                                     double amount, double maxDb = 12.0);
} // namespace eq
