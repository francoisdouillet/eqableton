#pragma once

#include <juce_dsp/juce_dsp.h>
#include "AnalyzerFifo.h"

namespace eq
{
// User settings of the spectrum analyzer (GUI preferences, saved with the project).
struct AnalyzerSettings
{
    int order = 12;          // FFT size = 2^order: 11..14 -> 2048..16384 points
    int speed = 1;           // 0 = fast, 1 = medium, 2 = slow (temporal smoothing / averaging)
    double smoothOct = 0.0;  // frequency smoothing width in octaves: 0, 1/12, 1/6, 1/3
    double tiltDb = 4.5;     // display tilt in dB/octave around 1 kHz (4.5 ~ flat pink noise)
};

struct SpectrumPeak
{
    double freq = 0;   // Hz (interpolated between FFT bins)
    float db = -120;   // displayed level (tilt included)
};

// Real-time spectrum analyzer, run on the GUI thread.
// - Samples arrive through the lock-free AnalyzerFifo (the audio thread never waits).
// - Each frame analyses the most recent fftSize samples with a Hann window; frames are
//   computed ~30 times per second, so successive windows overlap
//   (e.g. 4096 points at 48 kHz: hop ~1600 samples -> ~60 % overlap).
// - Level calibration: a full-scale sine reads 0 dB (Hann amplitude-normalised, no tilt).
class SpectrumAnalyzer
{
public:
    static constexpr int minOrder = 11, maxOrder = 14, maxSize = 1 << maxOrder;

    SpectrumAnalyzer();

    void pull (AnalyzerFifo& fifo);
    // Optional: also receives every pulled block (the queue has a single reader; EQ Match listens here)
    std::function<void (const float*, int)> tap;
    void push (const float* data, int n);           // feed samples directly (tests)
    void compute (double sampleRate, const AnalyzerSettings& s);

    void setFrozen (bool f) { frozen = f; }
    bool isFrozen() const   { return frozen; }

    int fftSize() const  { return 1 << order; }
    int numBins() const  { return fftSize() / 2; }
    float dbAt (int bin) const { return db[(size_t) juce::jlimit (1, numBins(), bin)]; }
    float levelAt (double freq, double sampleRate) const;     // interpolated, displayed dB
    const std::vector<SpectrumPeak>& peaks() const { return peakList; }

private:
    void setOrder (int o);
    void findPeaks (double sampleRate);

    int order = 0;
    std::unique_ptr<juce::dsp::FFT> fft;
    std::unique_ptr<juce::dsp::WindowingFunction<float>> window;
    std::vector<float> ring = std::vector<float> (maxSize, 0.0f);
    std::vector<float> fftData, db;
    std::vector<double> power, prefix;
    std::vector<float> scratch;   // reused by findPeaks (median computation)
    int writePos = 0;
    juce::int64 newSamples = 0;
    bool frozen = false;
    std::vector<SpectrumPeak> peakList;
};
} // namespace eq
