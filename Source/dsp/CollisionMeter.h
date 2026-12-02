#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace eq
{
// How much two tracks get in each other's way, frequency by frequency.
//
// Input: the smoothed spectra of both tracks (dB) on a common grid, several times per second.
// A frequency collides when, at the same moment:
//   - it matters to BOTH tracks: within 12 dB of each one's own strongest region (fades to 30 dB below),
//   - their levels are comparable: within 10 dB of each other (fades to nothing at 25 dB).
// Scores (0..1) rise in ~0.3 s and fall in ~1.2 s, so alternating sounds do not count as a collision
// and the display stays readable. A hint for the ear, not a verdict: two sounds may be meant to blend.
class CollisionMeter
{
public:
    static constexpr int perOctave = 12, size = 115;          // 25 Hz ... 18 kHz
    static double freqAt (int i) { return 25.0 * std::pow (2.0, i / (double) perOctave); }
    static constexpr float silenceDb = -66.0f;

    using Levels = std::array<float, size>;

    void update (const Levels& a, const Levels& b, double seconds)
    {
        const float pa = *std::max_element (a.begin(), a.end()), pb = *std::max_element (b.begin(), b.end());
        const bool both = pa > silenceDb && pb > silenceDb;
        const float up = (float) (1.0 - std::exp (-seconds / 0.3)), down = (float) (1.0 - std::exp (-seconds / 1.2));
        for (int i = 0; i < size; ++i)
        {
            const auto k = (size_t) i;
            float t = 0.0f;
            if (both && a[k] > silenceDb && b[k] > silenceDb)
                t = fade (pa - a[k], 12.0f, 30.0f) * fade (pb - b[k], 12.0f, 30.0f) * fade (std::abs (a[k] - b[k]), 10.0f, 25.0f);
            score[k] += (t - score[k]) * (t > score[k] ? up : down);
        }
    }

    float at (int i) const { return score[(size_t) i]; }
    const std::array<float, size>& scores() const { return score; }

    // Strongest collision, and where
    float worst() const { return *std::max_element (score.begin(), score.end()); }
    double worstFreq() const      // centre of the region that collides most (its scores are often all equal)
    {
        const auto s = spots (score, std::max (0.05f, worst() * 0.6f), 1);
        return s.empty() ? 0.0 : s[0].freq;
    }

    struct Spot { double freq; float score; };
    // Separate trouble spots: the centre of every region above the threshold, strongest first
    static std::vector<Spot> spots (const std::array<float, size>& s, float threshold = 0.45f, int maxSpots = 4)
    {
        std::vector<Spot> out;
        for (int i = 0; i < size;)
        {
            if (s[(size_t) i] < threshold) { ++i; continue; }
            int end = i;
            while (end < size && s[(size_t) end] >= threshold) ++end;
            // one marker per region; a wide one is cut into equal pieces of about an octave
            const int pieces = std::max (1, (int) std::lround ((end - i) / (double) perOctave - 0.25));
            for (int p = 0; p < pieces; ++p)
            {
                const int from = i + (end - i) * p / pieces, to = i + (end - i) * (p + 1) / pieces;
                double sum = 0, weight = 0;
                float top = 0;
                for (int k = from; k < to; ++k)
                {
                    const double w = s[(size_t) k] * s[(size_t) k];
                    sum += w * k; weight += w;
                    top = std::max (top, s[(size_t) k]);
                }
                out.push_back ({ freqAt (0) * std::pow (2.0, sum / weight / perOctave), top });
            }
            i = end;
        }
        std::stable_sort (out.begin(), out.end(), [] (const Spot& x, const Spot& y) { return x.score > y.score; });
        if ((int) out.size() > maxSpots) out.resize ((size_t) maxSpots);
        return out;
    }

private:
    static float fade (float x, float full, float none) { return std::clamp ((none - x) / (none - full), 0.0f, 1.0f); }
    std::array<float, size> score {};
};
} // namespace eq
