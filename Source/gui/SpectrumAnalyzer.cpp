#include "SpectrumAnalyzer.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

void SpectrumAnalyzer::pull (PrismEQProcessor::AnalyzerFifo& f)
{
    float tmp[2048];
    int got;
    while ((got = f.pull (tmp, 2048)) > 0)
    {
        for (int i = 0; i < got; ++i)
        {
            ring[(size_t) writePos] = tmp[i];
            writePos = (writePos + 1) & (size - 1);
        }
        newSamples += got;
    }
}

void SpectrumAnalyzer::compute (double sr)
{
    if (newSamples == 0)
    {
        for (auto& d : db) d = jmax (-120.0f, d - 1.5f);
        return;
    }
    newSamples = 0;

    for (int i = 0; i < size; ++i)
        fftData[(size_t) i] = ring[(size_t) ((writePos + i) & (size - 1))];
    std::fill (fftData.begin() + size, fftData.end(), 0.0f);

    window.multiplyWithWindowingTable (fftData.data(), (size_t) size);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float norm = 2.0f / (float) size;
    for (int k = 1; k <= size / 2; ++k)
    {
        const double f = k * sr / size;
        const float level = 20.0f * std::log10 (jmax (fftData[(size_t) k] * norm, 1e-9f))
                          + 4.5f * (float) std::log2 (f / 1000.0);   // pink-noise tilt
        auto& d = db[(size_t) k];
        d = level > d ? d * 0.4f + level * 0.6f : d * 0.85f + level * 0.15f;
    }
}

