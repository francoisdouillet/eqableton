#pragma once

#include <juce_dsp/juce_dsp.h>
#include "../PluginProcessor.h"

struct SpectrumAnalyzer
{
    static constexpr int order = 12, size = 1 << order;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann, true };
    std::vector<float> ring    = std::vector<float> (size, 0.0f);
    std::vector<float> fftData = std::vector<float> (size * 2, 0.0f);
    std::vector<float> db      = std::vector<float> (size / 2 + 1, -120.0f);
    int writePos = 0, newSamples = 0;

    void pull (PrismEQProcessor::AnalyzerFifo&);
    void compute (double sampleRate);
};
