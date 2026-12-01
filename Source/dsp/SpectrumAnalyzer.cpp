#include "SpectrumAnalyzer.h"

using namespace juce;

namespace eq
{
SpectrumAnalyzer::SpectrumAnalyzer() { setOrder (12); }

void SpectrumAnalyzer::setOrder (int o)
{
    order = jlimit (minOrder, maxOrder, o);
    const int n = 1 << order;
    fft = std::make_unique<dsp::FFT> (order);
    window = std::make_unique<dsp::WindowingFunction<float>> ((size_t) n, dsp::WindowingFunction<float>::hann, true);
    fftData.assign ((size_t) n * 2, 0.0f);
    db.assign ((size_t) n / 2 + 1, -120.0f);
    power.assign ((size_t) n / 2 + 1, 0.0);
    prefix.assign ((size_t) n / 2 + 2, 0.0);
    peakList.clear();
}

void SpectrumAnalyzer::push (const float* data, int n)
{
    for (int i = 0; i < n; ++i)
    {
        ring[(size_t) writePos] = data[i];
        writePos = (writePos + 1) & (maxSize - 1);
    }
    newSamples += n;
}

void SpectrumAnalyzer::pull (AnalyzerFifo& f)
{
    float tmp[2048];
    int got;
    while ((got = f.pull (tmp, 2048)) > 0)
    {
        push (tmp, got);   // always drained, even when frozen, so the queue never fills up
        if (tap) tap (tmp, got);
    }
}

float SpectrumAnalyzer::levelAt (double freq, double sr) const
{
    const double bin = jlimit (1.0, (double) numBins(), freq * fftSize() / sr);
    const int i = (int) bin;
    const float fr = (float) (bin - i);
    return db[(size_t) i] * (1.0f - fr) + db[(size_t) jmin (i + 1, numBins())] * fr;
}

void SpectrumAnalyzer::compute (double sr, const AnalyzerSettings& s)
{
    if (s.order != order) setOrder (s.order);
    if (frozen) { newSamples = 0; return; }

    // temporal smoothing: rise quickly, fall at the chosen speed
    static const float fallAlpha[] = { 0.5f, 0.15f, 0.05f };
    static const float decayDb[]   = { 3.0f, 1.5f, 0.75f };
    const int sp = jlimit (0, 2, s.speed);

    if (newSamples == 0)
    {
        for (auto& d : db) d = jmax (-120.0f, d - decayDb[sp]);   // no audio coming: let it fall
        return;
    }
    newSamples = 0;

    const int n = fftSize(), half = n / 2;
    for (int i = 0; i < n; ++i)
        fftData[(size_t) i] = ring[(size_t) ((writePos - n + i) & (maxSize - 1))];
    std::fill (fftData.begin() + n, fftData.end(), 0.0f);
    window->multiplyWithWindowingTable (fftData.data(), (size_t) n);
    fft->performFrequencyOnlyForwardTransform (fftData.data());

    const double norm = 2.0 / n;
    for (int k = 1; k <= half; ++k)
    {
        const double a = fftData[(size_t) k] * norm;
        power[(size_t) k] = a * a;
    }

    // fractional-octave smoothing: average power over [f / 2^(w/2), f * 2^(w/2)]
    if (s.smoothOct > 0.0)
    {
        prefix[0] = 0.0;
        for (int k = 1; k <= half; ++k) prefix[(size_t) k] = prefix[(size_t) k - 1] + power[(size_t) k];
        const double r = std::pow (2.0, s.smoothOct * 0.5);
        std::vector<double>& out = power;   // in place is fine: reads use prefix sums
        for (int k = 1; k <= half; ++k)
        {
            const int lo = jmax (1, (int) std::floor (k / r)), hi = jmin (half, (int) std::ceil (k * r));
            out[(size_t) k] = (prefix[(size_t) hi] - prefix[(size_t) lo - 1]) / (hi - lo + 1);
        }
    }

    for (int k = 1; k <= half; ++k)
    {
        const double f = k * sr / n;
        const float level = (float) (10.0 * std::log10 (jmax (power[(size_t) k], 1e-18)) + s.tiltDb * std::log2 (f / 1000.0));
        auto& d = db[(size_t) k];
        d = level > d ? d + (level - d) * 0.6f : d + (level - d) * fallAlpha[sp];
    }

    findPeaks (sr);
}

// Peaks are searched on a 1/48-octave grid (20 Hz - 20 kHz) so the cost does not depend
// on the FFT size. A peak must:
//  - be the maximum within +/- 1/12 octave,
//  - stand at least 12 dB above the MEDIAN level of the FFT bins within +/- 1/3 octave
//    (a median, not the minimum, so random noise maxima are not taken for resonances),
//  - not be a window side-lobe: a peak within 10 FFT bins of one more than 20 dB
//    stronger is discarded.
// The 8 strongest are kept.
void SpectrumAnalyzer::findPeaks (double sr)
{
    constexpr int perOct = 48;
    const double fLo = 20.0, fHi = jmin (20000.0, sr * 0.49);
    const int cells = (int) (std::log2 (fHi / fLo) * perOct);
    if (cells < 8) { peakList.clear(); return; }

    std::vector<float> cellDb ((size_t) cells, -200.0f);
    std::vector<int> cellBin ((size_t) cells, 1);
    const int n = fftSize(), half = n / 2;
    for (int k = 1; k <= half; ++k)
    {
        const double f = k * sr / n;
        if (f < fLo || f >= fHi) continue;
        const int c = jlimit (0, cells - 1, (int) (std::log2 (f / fLo) * perOct));
        if (db[(size_t) k] > cellDb[(size_t) c]) { cellDb[(size_t) c] = db[(size_t) k]; cellBin[(size_t) c] = k; }
    }
    // fill empty low-frequency cells (fewer bins than cells there)
    for (int c = 1; c < cells; ++c)
        if (cellDb[(size_t) c] <= -199.0f) { cellDb[(size_t) c] = cellDb[(size_t) c - 1]; cellBin[(size_t) c] = cellBin[(size_t) c - 1]; }

    struct Candidate { SpectrumPeak p; int bin; };
    std::vector<Candidate> found;
    const int near = perOct / 12;
    const double thirdOct = std::pow (2.0, 1.0 / 3.0);
    for (int c = 0; c < cells; ++c)
    {
        const float v = cellDb[(size_t) c];
        if (v < -80.0f) continue;
        bool isMax = true;
        for (int j = jmax (0, c - near); j <= jmin (cells - 1, c + near) && isMax; ++j)
            if (cellDb[(size_t) j] > v || (cellDb[(size_t) j] == v && j < c && cellBin[(size_t) j] != cellBin[(size_t) c])) isMax = false;
        if (! isMax) continue;

        // median of the FFT bins within +/- 1/3 octave
        const int k = cellBin[(size_t) c];
        const int lo = jmax (1, (int) std::floor (k / thirdOct)), hi = jmin (half, (int) std::ceil (k * thirdOct));
        scratch.assign (db.begin() + lo, db.begin() + hi + 1);
        auto mid = scratch.begin() + (std::ptrdiff_t) (scratch.size() / 2);
        std::nth_element (scratch.begin(), mid, scratch.end());
        if (v - *mid < 12.0f) continue;

        // parabolic interpolation around the FFT bin for a precise frequency
        double offset = 0.0;
        if (k > 1 && k < half)
        {
            const double a = db[(size_t) k - 1], b = db[(size_t) k], g = db[(size_t) k + 1];
            const double den = a - 2.0 * b + g;
            if (std::abs (den) > 1e-9) offset = jlimit (-0.5, 0.5, 0.5 * (a - g) / den);
        }
        found.push_back ({ { (k + offset) * sr / n, v }, k });
    }

    std::sort (found.begin(), found.end(), [] (const Candidate& x, const Candidate& y) { return x.p.db > y.p.db; });
    peakList.clear();
    std::vector<Candidate> kept;
    for (auto& cnd : found)
    {
        bool reject = false;
        for (auto& q : kept)
        {
            reject = reject || std::abs (std::log2 (cnd.p.freq / q.p.freq)) < 1.0 / 6.0;                 // too close
            reject = reject || (std::abs (cnd.bin - q.bin) <= 10 && q.p.db - cnd.p.db > 20.0f);           // side-lobe
        }
        if (! reject) { kept.push_back (cnd); peakList.push_back (cnd.p); }
        if (peakList.size() >= 8) break;
    }
}
} // namespace eq
