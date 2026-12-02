#include "SpectralDynamics.h"

namespace eq
{
void SpectralDynamics::prepare (double sampleRate)
{
    sr = sampleRate;
    constexpr double pi = 3.14159265358979323846;
    window.assign ((size_t) N, 0.0f);
    for (int j = 0; j < N; ++j) window[(size_t) j] = (float) std::sqrt (0.5 - 0.5 * std::cos (2.0 * pi * j / N));   // periodic sqrt-Hann
    for (auto* v : { &inL, &inR, &inSc, &outL, &outR }) v->assign ((size_t) N, 0.0f);
    for (auto* v : { &fbL, &fbR, &fbSc }) v->assign ((size_t) N * 2, 0.0f);
    level.assign ((size_t) bins, -200.0);
    levelSc.assign ((size_t) bins, -200.0);
    gainDb.assign ((size_t) bins, 0.0);
    smoothDb.assign ((size_t) bins, 0.0);
    for (auto& e : env) e.assign ((size_t) bins, -200.0f);
    reset();
}

void SpectralDynamics::reset()
{
    for (auto* v : { &inL, &inR, &inSc, &outL, &outR }) std::fill (v->begin(), v->end(), 0.0f);
    for (auto& e : env) std::fill (e.begin(), e.end(), -200.0f);
    for (auto& d : displayGainDb) d.store (0.0f);
    writePos = hopCount = outPos = 0;
}

double SpectralDynamics::weight (const Band& b, double f) const
{
    switch (b.type)
    {
        case LowShelf:  return 1.0 / (1.0 + std::pow (f / b.freq, 4.0));
        case HighShelf: return 1.0 / (1.0 + std::pow (b.freq / std::max (f, 1.0), 4.0));
        case TiltShelf:
        case FlatTilt:  return 1.0;
        default:
        {
            // smooth bell over the band's bandwidth (octaves) derived from its Q
            const double bw = 2.0 * std::asinh (1.0 / (2.0 * std::max (0.05, b.q))) / std::log (2.0);
            const double sigma = std::max (0.05, bw * 0.64);
            const double x = std::log2 (std::max (f, 1.0) / b.freq) / sigma;
            return std::exp (-0.5 * x * x);
        }
    }
}

void SpectralDynamics::process (float* l, float* r, const float* scL, const float* scR, int n, const std::array<Band, maxBands>& bands)
{
    stereo = r != nullptr;
    haveSc = scL != nullptr;
    for (int i = 0; i < n; ++i)
    {
        inL[(size_t) writePos] = l[i];
        inR[(size_t) writePos] = stereo ? r[i] : l[i];
        inSc[(size_t) writePos] = haveSc ? 0.5f * (scL[i] + (scR != nullptr ? scR[i] : scL[i])) : 0.0f;

        l[i] = outL[(size_t) outPos]; outL[(size_t) outPos] = 0.0f;
        if (stereo) { r[i] = outR[(size_t) outPos]; } outR[(size_t) outPos] = 0.0f;

        writePos = (writePos + 1) % N;
        outPos = (outPos + 1) % N;
        if (++hopCount == hop)
        {
            hopCount = 0;
            processFrame (bands);
        }
    }
}

void SpectralDynamics::processFrame (const std::array<Band, maxBands>& bands)
{
    // gather the last N samples (oldest first), windowed
    for (int j = 0; j < N; ++j)
    {
        const size_t idx = (size_t) ((writePos + j) % N);
        fbL[(size_t) j] = inL[idx] * window[(size_t) j];
        fbR[(size_t) j] = inR[idx] * window[(size_t) j];
        fbSc[(size_t) j] = inSc[idx] * window[(size_t) j];
    }
    std::fill (fbL.begin() + N, fbL.end(), 0.0f);
    std::fill (fbR.begin() + N, fbR.end(), 0.0f);
    std::fill (fbSc.begin() + N, fbSc.end(), 0.0f);
    fft.performRealOnlyForwardTransform (fbL.data(), true);
    fft.performRealOnlyForwardTransform (fbR.data(), true);
    bool anyExternal = false;
    for (auto& b : bands) anyExternal = anyExternal || (b.active && b.external);
    if (anyExternal && haveSc) fft.performRealOnlyForwardTransform (fbSc.data(), true);

    // sine-calibrated level: amplitude A at a bin centre reads 20 log10 (A)
    const double winSum = (double) N * 2.0 / 3.14159265358979323846;
    const double cal = 2.0 / winSum;
    auto mag2 = [] (const std::vector<float>& v, int k) { const double re = v[(size_t) (2 * k)], im = v[(size_t) (2 * k + 1)]; return re * re + im * im; };

    // Bin levels (dBFS). A pure tone spreads over a few bins (window main lobe): each bin takes
    // the loudest level within +/- 2 bins, so all the bins of one component get the same gain.
    auto levels = [&] (bool sc, std::vector<double>& out)
    {
        for (int k = 0; k < bins; ++k)
        {
            const double p = sc ? mag2 (fbSc, k) : std::max (mag2 (fbL, k), mag2 (fbR, k));
            smoothDb[(size_t) k] = 10.0 * std::log10 (p * cal * cal + 1e-20);
        }
        for (int k = 0; k < bins; ++k)
        {
            double m = -400.0;
            for (int j = std::max (0, k - 2); j <= std::min (bins - 1, k + 2); ++j) m = std::max (m, smoothDb[(size_t) j]);
            out[(size_t) k] = m;
        }
    };
    levels (false, level);
    if (anyExternal && haveSc) levels (true, levelSc);

    std::fill (gainDb.begin(), gainDb.end(), 0.0);
    const double frameSec = hop / sr;
    for (int bi = 0; bi < maxBands; ++bi)
    {
        const auto& b = bands[(size_t) bi];
        auto& e = env[(size_t) bi];
        // an external band with no sidechain connected stays static, like in the classic mode
        if (! b.active || (b.external && ! haveSc))
        {
            std::fill (e.begin(), e.end(), -200.0f);
            levelDb[(size_t) bi].store (-200.0f);
            continue;
        }
        const double reach = b.type == Bell ? std::exp (std::asinh (1.0 / (2.0 * b.q))) : 1.0;
        const double fLo = b.type == HighShelf ? b.freq : b.type == Bell ? b.freq / reach : 0.0;
        const double fHi = b.type == LowShelf ? b.freq : b.type == Bell ? b.freq * reach : 1.0e9;
        float loudest = -200.0f;
        const double atk = std::exp (-frameSec / std::max (1e-4, b.attackMs * 0.001));
        const double rel = std::exp (-frameSec / std::max (1e-4, b.releaseMs * 0.001));
        const auto& src = (b.external && haveSc) ? levelSc : level;
        for (int k = 1; k < bins; ++k)
        {
            const double lvl = src[(size_t) k];
            float& ek = e[(size_t) k];
            ek = (float) (lvl > ek ? atk * ek + (1.0 - atk) * lvl : rel * ek + (1.0 - rel) * lvl);
            if (const double f = k * sr / N; f >= fLo * 0.98 && f <= fHi * 1.02) loudest = std::max (loudest, ek);
            const double over = std::max (0.0, (double) ek - b.thresholdDb);
            if (over <= 0.0) continue;
            const double w = weight (b, k * sr / N);
            gainDb[(size_t) k] += w * std::copysign (std::min (std::abs (b.rangeDb), over * b.intensity), b.rangeDb);
        }
        levelDb[(size_t) bi].store (loudest);
    }

    // smooth the gain curve across neighbouring bins (avoids isolated flickering bins)
    for (int pass = 0; pass < 2; ++pass)
    {
        for (int k = 0; k < bins; ++k)
        {
            const double a = gainDb[(size_t) std::max (0, k - 1)], c = gainDb[(size_t) std::min (bins - 1, k + 1)];
            smoothDb[(size_t) k] = 0.25 * a + 0.5 * gainDb[(size_t) k] + 0.25 * c;
        }
        std::swap (gainDb, smoothDb);
    }

    for (int k = 0; k < bins; ++k)
    {
        const float g = (float) std::pow (10.0, std::clamp (gainDb[(size_t) k], -30.0, 30.0) / 20.0);
        fbL[(size_t) (2 * k)] *= g; fbL[(size_t) (2 * k + 1)] *= g;
        fbR[(size_t) (2 * k)] *= g; fbR[(size_t) (2 * k + 1)] *= g;
    }
    for (int i = 0; i < displayPoints; ++i)
    {
        const int k = std::clamp ((int) std::lround (displayFreq (i) * N / sr), 1, bins - 1);
        displayGainDb[(size_t) i].store ((float) gainDb[(size_t) k], std::memory_order_relaxed);
    }

    fft.performRealOnlyInverseTransform (fbL.data());
    fft.performRealOnlyInverseTransform (fbR.data());

    // overlap-add: sqrt-Hann x sqrt-Hann = Hann; Hann at 75 % overlap sums to 2
    for (int j = 0; j < N; ++j)
    {
        const size_t o = (size_t) ((outPos + j) % N);
        outL[o] += fbL[(size_t) j] * window[(size_t) j] * 0.5f;
        outR[o] += fbR[(size_t) j] * window[(size_t) j] * 0.5f;
    }
}
} // namespace eq
