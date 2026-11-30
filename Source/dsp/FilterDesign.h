#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

// Pure filter-design functions shared by the audio thread and the GUI.
namespace eq
{
// Order matters: the index is saved in projects. Only ever append new types.
enum Type { Bell = 0, LowShelf, LowCut, HighShelf, HighCut, Notch, BandPass, TiltShelf, AllPass, FlatTilt, NumTypes };
enum StereoMode { StereoBoth = 0, LeftOnly, RightOnly, MidOnly, SideOnly };

inline bool hasGain (int t) { return t == Bell || t == LowShelf || t == HighShelf || t == TiltShelf || t == FlatTilt; }
inline bool isCut (int t)   { return t == LowCut || t == HighCut; }

constexpr int maxSections = 8;
constexpr int numSlopes = 9;
// Index 8 = "Brickwall": a near-vertical cut in the FIR (Natural / Linear) modes; the
// zero-latency IIR engine cannot build a clean brickwall and uses its steepest slope (96).
constexpr int kBrickwall = 8;
constexpr int slopeDb[numSlopes] = { 6, 12, 18, 24, 36, 48, 72, 96, 96 };

// Flat Tilt: a straight line in dB over log-frequency across the audible range, made of
// one first-order shelf per octave (midpoints 28 Hz ... 14.5 kHz). gainDb = total change
// from 20 Hz to 20 kHz (slope = gainDb / 10 dB per octave), 0 dB at the band frequency.
constexpr int kFlatTiltShelves = 10;
inline double flatTiltShelfFreq (int k) { return 20.0 * std::pow (2.0, k + 0.5); }

struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

struct Cascade
{
    std::array<Biquad, maxSections> s {};
    int n = 0;

    void add (double b0, double b1, double b2, double a0, double a1, double a2)
    {
        if (n >= maxSections) return;
        auto& q = s[(size_t) n++];
        q.b0 = b0 / a0; q.b1 = b1 / a0; q.b2 = b2 / a0;
        q.a1 = a1 / a0; q.a2 = a2 / a0;
    }
};

inline Cascade design (int type, double freq, double gainDb, double Q, int slopeIdx, double sr)
{
    constexpr double pi = 3.14159265358979323846;
    Cascade c;
    freq = std::clamp (freq, 5.0, sr * 0.499);
    Q = std::clamp (Q, 0.01, 100.0);
    const double w0 = 2.0 * pi * freq / sr;
    const double cw = std::cos (w0), sw = std::sin (w0);
    const double alpha = sw / (2.0 * Q);

    auto highShelf = [&] (double g)
    {
        const double A = std::pow (10.0, g / 40.0), sA = 2.0 * std::sqrt (A) * alpha;
        c.add (A * ((A + 1) + (A - 1) * cw + sA), -2 * A * ((A - 1) + (A + 1) * cw), A * ((A + 1) + (A - 1) * cw - sA),
               (A + 1) - (A - 1) * cw + sA, 2 * ((A - 1) - (A + 1) * cw), (A + 1) - (A - 1) * cw - sA);
    };

    switch (type)
    {
        case Bell:
        {
            const double A = std::pow (10.0, gainDb / 40.0);
            c.add (1 + alpha * A, -2 * cw, 1 - alpha * A, 1 + alpha / A, -2 * cw, 1 - alpha / A);
            break;
        }
        case LowShelf:
        {
            const double A = std::pow (10.0, gainDb / 40.0), sA = 2.0 * std::sqrt (A) * alpha;
            c.add (A * ((A + 1) - (A - 1) * cw + sA), 2 * A * ((A - 1) - (A + 1) * cw), A * ((A + 1) - (A - 1) * cw - sA),
                   (A + 1) + (A - 1) * cw + sA, -2 * ((A - 1) + (A + 1) * cw), (A + 1) + (A - 1) * cw - sA);
            break;
        }
        case HighShelf: highShelf (gainDb); break;
        case TiltShelf:
        {
            // -g/2 below the pivot, +g/2 above it
            highShelf (gainDb);
            const double k = std::pow (10.0, -gainDb / 40.0);
            c.s[0].b0 *= k; c.s[0].b1 *= k; c.s[0].b2 *= k;
            break;
        }
        case Notch:    c.add (1, -2 * cw, 1, 1 + alpha, -2 * cw, 1 - alpha); break;
        case BandPass: c.add (alpha, 0, -alpha, 1 + alpha, -2 * cw, 1 - alpha); break;
        // Second-order all-pass: flat magnitude, phase goes 0 -> -360 deg, -180 deg at freq; Q sets how fast
        case AllPass:  c.add (1 - alpha, -2 * cw, 1 + alpha, 1 + alpha, -2 * cw, 1 - alpha); break;
        case FlatTilt:
        {
            // first-order high shelves (bilinear, prewarped at their midpoint), two per biquad
            const double A = std::pow (10.0, gainDb / 10.0 / 20.0), sqA = std::sqrt (A);
            double pb0 = 1, pb1 = 0, pa0 = 1, pa1 = 0;
            bool pending = false;
            for (int k = 0; k < kFlatTiltShelves; ++k)
            {
                const double fc = flatTiltShelfFreq (k);
                if (fc >= sr * 0.45) break;
                const double invK = 1.0 / std::tan (pi * fc / sr);
                // H(s') = A (s' + 1/sqrt A) / (s' + sqrt A), s' = s / wc
                const double b0 = A * (invK + 1.0 / sqA), b1 = A * (1.0 / sqA - invK);
                const double a0 = invK + sqA, a1 = sqA - invK;
                if (! pending) { pb0 = b0; pb1 = b1; pa0 = a0; pa1 = a1; pending = true; }
                else
                {
                    c.add (pb0 * b0, pb0 * b1 + pb1 * b0, pb1 * b1, pa0 * a0, pa0 * a1 + pa1 * a0, pa1 * a1);
                    pending = false;
                }
            }
            if (pending) c.add (pb0, pb1, 0, pa0, pa1, 0);
            // normalise to 0 dB at the band frequency (the pivot)
            const auto z1 = std::polar (1.0, -w0), z2 = z1 * z1;
            std::complex<double> h (1.0, 0.0);
            for (int i = 0; i < c.n; ++i)
            {
                const auto& s = c.s[(size_t) i];
                h *= (s.b0 + s.b1 * z1 + s.b2 * z2) / (1.0 + s.a1 * z1 + s.a2 * z2);
            }
            const double norm = 1.0 / std::max (1e-12, std::abs (h));
            c.s[0].b0 *= norm; c.s[0].b1 *= norm; c.s[0].b2 *= norm;
            break;
        }
        case LowCut:
        case HighCut:
        {
            const bool hp = type == LowCut;
            const int order = slopeDb[std::clamp (slopeIdx, 0, numSlopes - 1)] / 6;
            const double resonance = Q / 0.7071067811865476;

            if (order % 2 == 1)
            {
                const double K = std::tan (w0 * 0.5);
                if (hp) c.add (1, -1, 0, 1 + K, K - 1, 0);
                else    c.add (K, K, 0, 1 + K, K - 1, 0);
            }

            const int pairs = order / 2;
            for (int k = 1; k <= pairs; ++k)
            {
                const bool even = order % 2 == 0;
                double qk = even ? 1.0 / (2.0 * std::sin (pi * (2 * k - 1) / (2.0 * order)))
                                 : 1.0 / (2.0 * std::cos (k * pi / order));
                if ((even && k == 1) || (! even && k == pairs))
                    qk *= resonance;

                const double a = sw / (2.0 * qk);
                if (hp) c.add ((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + a, -2 * cw, 1 - a);
                else    c.add ((1 - cw) / 2, 1 - cw, (1 - cw) / 2, 1 + a, -2 * cw, 1 - a);
            }
            break;
        }
        default: break;
    }
    return c;
}

// Q of the k-th second-order section (1-based) of a Butterworth cut of the given order;
// the highest-Q section is multiplied by `resonance` (= band Q / 0.707).
inline double butterworthSectionQ (int order, int k, double resonance)
{
    constexpr double pi = 3.14159265358979323846;
    const bool even = order % 2 == 0;
    const int pairs = order / 2;
    double qk = even ? 1.0 / (2.0 * std::sin (pi * (2 * k - 1) / (2.0 * order)))
                     : 1.0 / (2.0 * std::cos (k * pi / order));
    if ((even && k == 1) || (! even && k == pairs)) qk *= resonance;
    return qk;
}

// Response of the ANALOG prototype of a band at frequency f (s = j f / f0), the filter the
// digital design imitates. Used by the Natural / Linear phase modes, which reproduce it
// with FIR filters (no "cramping" of the curve near Nyquist).
inline std::complex<double> analogResponse (int type, double f0, double gainDb, double Q, int slopeIdx, double f)
{
    using C = std::complex<double>;
    Q = std::clamp (Q, 0.01, 100.0);
    const C s (0.0, f / std::max (1e-6, f0));
    const double A = std::pow (10.0, gainDb / 40.0), sq = std::sqrt (A);
    const C one (1.0, 0.0);
    switch (type)
    {
        case Bell:      return (s * s + s * (A / Q) + one) / (s * s + s / (A * Q) + one);
        case LowShelf:  return A * (s * s + s * (sq / Q) + A) / (A * s * s + s * (sq / Q) + one);
        case HighShelf: return A * (A * s * s + s * (sq / Q) + one) / (s * s + s * (sq / Q) + A);
        case TiltShelf: return (A * (A * s * s + s * (sq / Q) + one) / (s * s + s * (sq / Q) + A)) / A;
        case Notch:     return (s * s + one) / (s * s + s / Q + one);
        case BandPass:  return (s / Q) / (s * s + s / Q + one);
        case AllPass:   return (s * s - s / Q + one) / (s * s + s / Q + one);
        case FlatTilt:
        {
            // same shelves as the digital design, normalised to 0 dB at f0
            const double a = std::pow (10.0, gainDb / 10.0 / 20.0), sqa = std::sqrt (a);
            auto chain = [&] (double freq)
            {
                C h = one;
                for (int k = 0; k < kFlatTiltShelves; ++k)
                {
                    const C sk (0.0, freq / flatTiltShelfFreq (k));
                    h *= a * (sk + 1.0 / sqa) / (sk + sqa);
                }
                return h;
            };
            return chain (f) / std::abs (chain (f0));
        }
        case LowCut:
        case HighCut:
        {
            const bool hp = type == LowCut;
            if (slopeIdx == kBrickwall)
            {
                // near-vertical cut: power-complementary transition over +/- 1/24 octave, -120 dB floor
                const double w = 1.0 / 24.0, r = std::log2 (std::max (f, 1e-6) / f0) * (hp ? 1.0 : -1.0);
                const double m = r <= -w ? 0.0 : r >= w ? 1.0 : std::sin (3.14159265358979323846 * 0.25 * (1.0 + r / w));
                return C (std::max (m, 1e-6), 0.0);
            }
            const int order = slopeDb[std::clamp (slopeIdx, 0, numSlopes - 1)] / 6;
            const double resonance = Q / 0.7071067811865476;
            C h = one;
            if (order % 2 == 1) h *= hp ? s / (s + one) : one / (s + one);
            for (int k = 1; k <= order / 2; ++k)
            {
                const double qk = butterworthSectionQ (order, k, resonance);
                h *= (hp ? s * s : one) / (s * s + s / qk + one);
            }
            return h;
        }
        default: return one;
    }
}

inline double analogMagnitudeDb (int type, double f0, double gainDb, double Q, int slopeIdx, double f)
{
    return 20.0 * std::log10 (std::max (std::abs (analogResponse (type, f0, gainDb, Q, slopeIdx, f)), 1e-12));
}

inline double magnitudeDb (const Cascade& c, double freq, double sr)
{
    constexpr double pi = 3.14159265358979323846;
    const auto z1 = std::polar (1.0, -2.0 * pi * freq / sr);
    const auto z2 = z1 * z1;
    std::complex<double> h (1.0, 0.0);
    for (int i = 0; i < c.n; ++i)
    {
        const auto& s = c.s[(size_t) i];
        h *= (s.b0 + s.b1 * z1 + s.b2 * z2) / (1.0 + s.a1 * z1 + s.a2 * z2);
    }
    return 20.0 * std::log10 (std::max (std::abs (h), 1e-12));
}

// Transposed direct form II, one cascade, state z[section][2]
inline double run (const Cascade& c, double (*z)[2], double x)
{
    for (int i = 0; i < c.n; ++i)
    {
        const auto& s = c.s[(size_t) i];
        const double y = s.b0 * x + z[i][0];
        z[i][0] = s.b1 * x - s.a1 * y + z[i][1];
        z[i][1] = s.b2 * x - s.a2 * y;
        x = y;
    }
    return x;
}
} // namespace eq
