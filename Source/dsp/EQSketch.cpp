#include "EQSketch.h"
#include <algorithm>
#include <numeric>

namespace eq
{
namespace
{
constexpr int N = SketchGrid::size;
constexpr double kTolerance = 1.0;   // dB: stop adding bands once the fit is this close

double bandDb (const SketchBand& b, double f) { return analogMagnitudeDb (b.type, b.freq, b.gainDb, b.q, kSlope12, f); }

std::vector<double> response (const std::vector<SketchBand>& bands)
{
    std::vector<double> r ((size_t) N, 0.0);
    for (const auto& b : bands)
        for (int i = 0; i < N; ++i) r[(size_t) i] += bandDb (b, SketchGrid::freqAt (i));
    return r;
}


// Least-squares gain of a band shape against a residual. The dB shape of these filters
// is close to proportional to their gain, so one linear step plus one correction is enough.
double fitGain (SketchBand b, const std::vector<double>& residual, double lo, double hi)
{
    for (int pass = 0; pass < 2; ++pass)
    {
        const double g0 = std::abs (b.gainDb) > 0.5 ? b.gainDb : 6.0;
        b.gainDb = g0;
        double num = 0, den = 0;
        for (int i = 0; i < N; ++i)
        {
            const double s = bandDb (b, SketchGrid::freqAt (i)) / g0;   // response per dB of gain
            num += residual[(size_t) i] * s;
            den += s * s;
        }
        b.gainDb = den > 1e-12 ? std::clamp (num / den, lo, hi) : 0.0;
    }
    return b.gainDb;
}
} // namespace

double sketchResponseDb (const std::vector<SketchBand>& bands, double f)
{
    double r = 0;
    for (const auto& b : bands) r += bandDb (b, f);
    return r;
}

std::vector<SketchBand> fitSketch (const std::vector<double>& targetIn, int maxBands, double maxQ)
{
    std::vector<SketchBand> bands;
    if ((int) targetIn.size() != N || maxBands <= 0) return bands;

    // 1. smooth the drawing: two passes of a 1/4-octave moving average
    std::vector<double> t = targetIn;
    for (int pass = 0; pass < 2; ++pass)
    {
        std::vector<double> s ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            double sum = 0; int cnt = 0;
            for (int j = std::max (0, i - 1); j <= std::min (N - 1, i + 1); ++j) { sum += t[(size_t) j]; ++cnt; }
            s[(size_t) i] = sum / cnt;
        }
        t = s;
    }
    for (auto& v : t) v = std::clamp (v, -30.0, 30.0);

    // gains may not go beyond what was drawn (+/- 3 dB): no over-correction
    const double tMin = std::min (0.0, *std::min_element (t.begin(), t.end())) - 3.0;
    const double tMax = std::max (0.0, *std::max_element (t.begin(), t.end())) + 3.0;

    std::vector<double> resp ((size_t) N, 0.0);
    for (int iter = 0; iter < maxBands; ++iter)
    {
        std::vector<double> r ((size_t) N);
        for (int i = 0; i < N; ++i) r[(size_t) i] = t[(size_t) i] - resp[(size_t) i];
        const double e0 = std::inner_product (r.begin(), r.end(), r.begin(), 0.0);
        double maxAbs = 0; int iMax = 0;
        for (int i = 0; i < N; ++i) if (std::abs (r[(size_t) i]) > maxAbs) { maxAbs = std::abs (r[(size_t) i]); iMax = i; }
        if (maxAbs < kTolerance) break;   // a hand drawing is not more precise than ~1 dB

        std::vector<SketchBand> candidates;
        // bell around the largest deviation, width from where it falls to half
        {
            const double half = r[(size_t) iMax] * 0.5;
            int iL = iMax, iR = iMax;
            while (iL > 0 && std::abs (r[(size_t) iL - 1]) > std::abs (half) && (r[(size_t) iL - 1] > 0) == (half > 0)) --iL;
            while (iR < N - 1 && std::abs (r[(size_t) iR + 1]) > std::abs (half) && (r[(size_t) iR + 1] > 0) == (half > 0)) ++iR;
            const double bw = std::max (1.0 / 6.0, (iR - iL + 1) / (double) SketchGrid::perOctave);
            const double p = std::pow (2.0, bw);
            SketchBand bell { Bell, SketchGrid::freqAt (iMax), r[(size_t) iMax], std::clamp (std::sqrt (p) / (p - 1.0), 0.3, maxQ) };
            candidates.push_back (bell);
        }
        // shelves when the deviation reaches an edge: corner where it falls to half
        for (int side = 0; side < 2; ++side)
        {
            const int edge = side == 0 ? 0 : N - 1;
            const double v = r[(size_t) edge];
            if (std::abs (v) < 0.5) continue;
            int i = edge;
            const int stepDir = side == 0 ? 1 : -1;
            while (i + stepDir >= 0 && i + stepDir < N && std::abs (r[(size_t) (i + stepDir)]) > std::abs (v) * 0.5
                   && (r[(size_t) (i + stepDir)] > 0) == (v > 0)) i += stepDir;
            candidates.push_back ({ side == 0 ? LowShelf : HighShelf, SketchGrid::freqAt (i), v, 0.71 });
        }

        // keep the candidate that reduces the error most
        double bestE = e0; SketchBand best; bool found = false;
        for (auto c : candidates)
        {
            c.gainDb = fitGain (c, r, tMin, tMax);
            std::vector<double> after = r;
            for (int i = 0; i < N; ++i) after[(size_t) i] -= bandDb (c, SketchGrid::freqAt (i));
            const double e = std::inner_product (after.begin(), after.end(), after.begin(), 0.0);
            if (e < bestE) { bestE = e; best = c; found = true; }
        }
        if (! found || e0 - bestE < 0.05 * e0) break;   // the new band would barely help
        bands.push_back (best);

        // 3. re-fit every gain given the others
        for (int sweep = 0; sweep < 3; ++sweep)
            for (size_t k = 0; k < bands.size(); ++k)
            {
                std::vector<SketchBand> others = bands;
                others.erase (others.begin() + (std::ptrdiff_t) k);
                const auto ro = response (others);
                std::vector<double> rk ((size_t) N);
                for (int i = 0; i < N; ++i) rk[(size_t) i] = t[(size_t) i] - ro[(size_t) i];
                bands[k].gainDb = fitGain (bands[k], rk, tMin, tMax);
            }
        resp = response (bands);
    }

    // 5. drop bands that do (almost) nothing
    bands.erase (std::remove_if (bands.begin(), bands.end(), [] (const SketchBand& b) { return std::abs (b.gainDb) < 0.25; }), bands.end());
    return bands;
}
} // namespace eq
