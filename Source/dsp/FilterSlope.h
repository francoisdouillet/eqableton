#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

// Continuous filter slopes, from 6 to 96 dB per octave (included by FilterDesign.h).
//
// A filter of whole order N has a slope of 6 N dB/oct. For the slopes in between, the filter of
// the next whole order M is bent towards the one below it:
//   - its poles glide from the Butterworth positions of order M to those of order M - 1 (plus one
//     real pole, which ends up cancelled);
//   - cuts: a chain of real pole / zero pairs lifts the stop band to the wanted slope;
//   - shelves and bells: the extra order receives a shrinking share of the gain.
// Every filter keeps its usual reference at the band frequency: -3 dB for cuts (Q 0.71),
// half of the gain for shelves and at the bandwidth edges of bells.
namespace eq
{
constexpr int maxSections = 10;

// Steps offered in menus, and the only values that existed up to state version 8 (saved as an index)
constexpr int numSlopes = 9;
constexpr int kBrickwall = 8;                 // index of "Brickwall"
constexpr double kBrickwallDb = 120.0;        // its value as a continuous slope
constexpr double slopeDb[numSlopes] = { 6, 12, 18, 24, 36, 48, 72, 96, kBrickwallDb };

// Slope in dB/oct. A type of its own, so that an old step index can never be taken for dB/oct.
struct Slope
{
    explicit constexpr Slope (double d) : db (d) {}
    double db;
    bool brickwall() const { return db > 108.0; }
};
constexpr Slope kSlope12 { 12.0 };
inline Slope slopeFromIndex (int i) { return Slope (slopeDb[std::clamp (i, 0, numSlopes - 1)]); }

// Host range (0..1) <-> dB/oct. The old steps sit exactly where they used to (index / 8), so the
// automation and the MIDI mappings of existing projects keep their meaning.
inline double slopeFromNorm (double n)
{
    const double x = std::clamp (n, 0.0, 1.0) * 8.0;
    if (x >= 7.5) return kBrickwallDb;
    if (x >= 7.0) return 96.0;
    const int i = (int) x;
    return slopeDb[i] + (slopeDb[i + 1] - slopeDb[i]) * (x - i);
}

inline double slopeToNorm (double db)
{
    if (db > 108.0) return 1.0;
    if (db >= 96.0) return 7.0 / 8.0;
    for (int i = 0; i < 7; ++i)
        if (db < slopeDb[i + 1]) return (i + std::max (0.0, (db - slopeDb[i]) / (slopeDb[i + 1] - slopeDb[i]))) / 8.0;
    return 7.0 / 8.0;
}

namespace slope_detail
{
// One section in s (normalised to the band frequency): (b2 s^2 + b1 s + b0) / (a2 s^2 + a1 s + a0)
struct Section { double b2, b1, b0, a2, a1, a0; };

struct Sections
{
    std::array<Section, maxSections> s {};
    int n = 0;
    void add (Section x) { if (n < maxSections) s[(size_t) n++] = x; }
};

constexpr double kPi = 3.14159265358979323846;

// Poles of the (fractional) Butterworth prototype: angles from the negative real axis.
struct Poles
{
    int M = 1;                                // whole order just above nu
    double t = 0.0, u = 0.0;                  // 0 = exactly M, 1 = exactly M - 1 (u: bent for the flattest pass band)
    std::array<double, 8> theta {};           // conjugate pairs; the last one is the sharpest
    int pairs = 0;
    bool real = false;

    explicit Poles (double nu)
    {
        M = std::max (1, (int) std::ceil (nu - 1e-9));
        t = std::clamp (M - nu, 0.0, 1.0);
        u = M <= 2 ? t : std::pow (t, 0.7);
        real = M % 2 == 1;
        pairs = M / 2;
        const int n = M - 1;
        for (int j = 1; j <= pairs; ++j)
        {
            const double from = real ? j * kPi / M : (2 * j - 1) * kPi / (2.0 * M);
            const double to   = n == 0 ? 0.0 : real ? (2 * j - 1) * kPi / (2.0 * n) : (j - 1) * kPi / n;
            theta[(size_t) j - 1] = from + (to - from) * u;
        }
    }
};

// High-pass of order nu in p, -3 dB at p = 1 (with resonance = 1). lift = number of real pairs (even).
inline Sections highPass (double nu, double resonance, int lift)
{
    const Poles po (nu);
    constexpr double ratio = 3.182;           // one real pair every 1.67 octave
    const bool frac = po.t > 1e-9;

    // squared gain at w, without resonance
    auto power = [&] (double w)
    {
        const double w2 = w * w;
        double m = po.real ? w2 / (w2 + 1.0) : 1.0;
        for (int j = 0; j < po.pairs; ++j)
        {
            const double b = 2.0 * std::cos (po.theta[(size_t) j]);
            m *= w2 * w2 / ((1.0 - w2) * (1.0 - w2) + b * b * w2);
        }
        if (frac)
        {
            double z = 1.0;
            const double drop = std::pow (ratio, -po.t);
            for (int k = 0; k < lift; ++k, z /= ratio) m *= (w2 + z * z) / (w2 + z * z * drop * drop);
        }
        return m;
    };
    double w3 = 1.0;
    if (frac)   // where the bent filter really is at -3 dB
    {
        double lo = 0.5, hi = 2.0;
        for (int i = 0; i < 24; ++i) { w3 = std::sqrt (lo * hi); (power (w3) < 0.5 ? lo : hi) = w3; }
    }

    Sections out;
    auto add = [&] (Section x)                // p -> p * w3
    {
        x.b2 *= w3 * w3; x.a2 *= w3 * w3; x.b1 *= w3; x.a1 *= w3;
        out.add (x);
    };
    if (po.real) add ({ 0, 1, 0, 0, 1, 1 });
    for (int j = 0; j < po.pairs; ++j)
    {
        // the resonance goes to the sharpest pair, and fades away with it when order 1 is approached
        const double res = j == po.pairs - 1 ? (po.M == 2 ? std::pow (resonance, 1.0 - po.u) : resonance) : 1.0;
        add ({ 1, 0, 0, 1, 2.0 * std::cos (po.theta[(size_t) j]) / res, 1 });
    }
    if (frac)
    {
        const double drop = std::pow (ratio, -po.t);
        double z = 1.0;
        for (int k = 0; k + 1 < lift; k += 2)
        {
            const double z1 = z, z2 = z / ratio, p1 = z1 * drop, p2 = z2 * drop;
            add ({ 1, z1 + z2, z1 * z2, 1, p1 + p2, p1 * p2 });
            z /= ratio * ratio;
        }
    }
    return out;
}

// Low shelf of order nu in p: gain G (linear) at p = 0, sqrt (G) at p = 1, 1 far above.
inline Sections lowShelf (double nu, double G, double resonance)
{
    const Poles po (nu);
    const double lg = std::log (G) / (2.0 * nu);
    const double rho = std::exp (lg), rhoExtra = std::exp (lg * (1.0 - po.t));   // the extra order loses its share of the gain
    Sections out;
    if (po.real) out.add ({ 0, 1, rhoExtra, 0, 1, 1.0 / rhoExtra });
    for (int j = 0; j < po.pairs; ++j)
    {
        const double ra = rho, rb = (! po.real && j == 0) ? rhoExtra : rho;
        const double res = j == po.pairs - 1 ? (po.M == 2 ? std::pow (resonance, 1.0 - po.u) : resonance) : 1.0;
        const double c = std::cos (po.theta[(size_t) j]) / res;
        out.add ({ 1, c * (ra + rb), ra * rb, 1, c * (1.0 / ra + 1.0 / rb), 1.0 / (ra * rb) });
    }
    return out;
}

inline Sections reversed (Sections x)         // s -> 1 / s : low <-> high
{
    for (int i = 0; i < x.n; ++i) { std::swap (x.s[(size_t) i].b2, x.s[(size_t) i].b0); std::swap (x.s[(size_t) i].a2, x.s[(size_t) i].a0); }
    // a first-order section (p + r) became (1 + r p) * p / p: shift it back to degree 1
    for (int i = 0; i < x.n; ++i)
    {
        auto& q = x.s[(size_t) i];
        if (q.b0 == 0.0 && q.a0 == 0.0) { q.b0 = q.b1; q.b1 = q.b2; q.b2 = 0.0; q.a0 = q.a1; q.a1 = q.a2; q.a2 = 0.0; }
    }
    return x;
}

// Low/high-type prototype in p -> band-type filter around 1 rad/s: p = Q (s^2 + 1) / s.
// Every root of p gives one second-order factor in s.
inline Sections aroundCentre (const Sections& in, double Q)
{
    struct Quad { double c2, c1, c0; };
    // factors of c2 p^2 + c1 p + c0 (times s^degree); returns the gain in front
    auto factor = [Q] (double c2, double c1, double c0, int degree, Quad* f)
    {
        const Quad plainS { 0, 1, 0 };
        auto fromRoot = [Q] (double r) { return Quad { 1, -r / Q, 1 }; };
        if (degree == 1)
        {
            if (c1 != 0.0) { f[0] = fromRoot (-c0 / c1); return c1 * Q; }
            f[0] = plainS;
            return c0;
        }
        if (c2 == 0.0)
        {
            f[1] = plainS;
            if (c1 != 0.0) { f[0] = fromRoot (-c0 / c1); return c1 * Q; }
            f[0] = plainS;
            return c0;
        }
        const double h = -c1 / (2.0 * c2), d = h * h - c0 / c2;
        if (d >= 0.0)
        {
            const double r = std::sqrt (d);
            f[0] = fromRoot (h - r); f[1] = fromRoot (h + r);
        }
        else
        {
            // complex roots: each one gives s^2 - (r/Q) s + 1 = 0, solutions s1 and 1/s1
            const std::complex<double> r (h / Q, std::sqrt (-d) / Q);
            auto root = std::sqrt (r * r - 4.0);
            auto s1 = (r + root) * 0.5;
            if (std::norm (s1) < 1.0) s1 = 1.0 / s1;
            const double m = std::norm (s1), re = s1.real();
            f[0] = { 1, -2.0 * re, m };
            f[1] = { 1, -2.0 * re / m, 1.0 / m };
        }
        return c2 * Q * Q;
    };
    Sections out;
    for (int i = 0; i < in.n; ++i)
    {
        const auto& x = in.s[(size_t) i];
        const int degree = (x.a2 != 0.0 || x.b2 != 0.0) ? 2 : 1;
        Quad nu[2], de[2];
        const double g = factor (x.b2, x.b1, x.b0, degree, nu) / factor (x.a2, x.a1, x.a0, degree, de);
        for (int k = 0; k < degree; ++k)
        {
            const double gk = k == 0 ? g : 1.0;
            out.add ({ nu[k].c2 * gk, nu[k].c1 * gk, nu[k].c0 * gk, de[k].c2, de[k].c1, de[k].c0 });
        }
    }
    return out;
}
} // namespace slope_detail
} // namespace eq
