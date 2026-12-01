#include "SpectrumMatch.h"

namespace eq
{
SpectrumAverager::SpectrumAverager() { reset(); }

void SpectrumAverager::reset()
{
    std::fill (buf.begin(), buf.end(), 0.0f);
    std::fill (powerSum.begin(), powerSum.end(), 0.0);
    fill = 0;
    frameCount = 0;
}

void SpectrumAverager::push (const float* data, int n)
{
    for (int i = 0; i < n; ++i)
    {
        buf[(size_t) fill++] = data[i];
        if (fill == size)
        {
            analyse();
            std::copy (buf.begin() + hop, buf.end(), buf.begin());   // 50 % overlap
            fill = size - hop;
        }
    }
}

void SpectrumAverager::analyse()
{
    std::copy (buf.begin(), buf.end(), work.begin());
    std::fill (work.begin() + size, work.end(), 0.0f);
    window.multiplyWithWindowingTable (work.data(), (size_t) size);
    fft.performFrequencyOnlyForwardTransform (work.data());
    for (int k = 0; k <= size / 2; ++k)
        powerSum[(size_t) k] += (double) work[(size_t) k] * work[(size_t) k];
    ++frameCount;
}

std::vector<double> SpectrumAverager::gridDb (double sr) const
{
    std::vector<double> out ((size_t) SketchGrid::size, -200.0);
    if (frameCount == 0) return out;
    const double r = std::pow (2.0, 1.0 / 6.0);   // +/- 1/6 octave = 1/3-octave band
    for (int i = 0; i < SketchGrid::size; ++i)
    {
        const double f = SketchGrid::freqAt (i);
        int lo = (int) std::floor (f / r * size / sr), hi = (int) std::ceil (f * r * size / sr);
        lo = juce::jlimit (1, size / 2, lo);
        hi = juce::jlimit (lo, size / 2, hi);
        double sum = 0;
        for (int k = lo; k <= hi; ++k) sum += powerSum[(size_t) k];
        const double mean = sum / (hi - lo + 1) / frameCount;
        out[(size_t) i] = 10.0 * std::log10 (mean + 1e-30);
    }
    return out;
}

std::vector<double> matchCorrection (const std::vector<double>& ref, const std::vector<double>& src, double amount, double maxDb)
{
    const int N = SketchGrid::size;
    std::vector<double> out ((size_t) N, 0.0);
    if ((int) ref.size() != N || (int) src.size() != N) return out;

    const double refMax = *std::max_element (ref.begin(), ref.end());
    const double srcMax = *std::max_element (src.begin(), src.end());

    std::vector<double> d ((size_t) N, 0.0), w ((size_t) N, 0.0);
    for (int i = 0; i < N; ++i)
    {
        const double f = SketchGrid::freqAt (i);
        double wi = 1.0;
        if (f < 40.0)    wi = juce::jlimit (0.0, 1.0, std::log2 (f / 25.0) / std::log2 (40.0 / 25.0));
        if (f > 16000.0) wi = juce::jlimit (0.0, 1.0, 1.0 - std::log2 (f / 16000.0) / std::log2 (20000.0 / 16000.0));
        const bool reliable = ref[(size_t) i] > refMax - 70.0 && src[(size_t) i] > srcMax - 70.0;
        if (! reliable) wi = 0.0;
        w[(size_t) i] = wi;
        d[(size_t) i] = ref[(size_t) i] - src[(size_t) i];
    }
    double sw = 0, swd = 0;
    for (int i = 0; i < N; ++i) { sw += w[(size_t) i]; swd += w[(size_t) i] * d[(size_t) i]; }
    const double mean = sw > 0 ? swd / sw : 0.0;   // overall level difference: not a tonal change
    for (int i = 0; i < N; ++i)
        out[(size_t) i] = juce::jlimit (-maxDb, maxDb, (d[(size_t) i] - mean) * w[(size_t) i]) * juce::jlimit (0.0, 1.0, amount);
    return out;
}
} // namespace eq
