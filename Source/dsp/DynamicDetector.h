#pragma once

#include "FilterDesign.h"

namespace eq
{
// Level detector of a dynamic band: a band-pass filter tuned to the band,
// followed by a peak envelope follower (attack / release in seconds).
class DynamicDetector
{
public:
    void prepare (double sampleRate, double attackSec = 0.005, double releaseSec = 0.080)
    {
        atk = std::exp (-1.0 / (attackSec * sampleRate));
        rel = std::exp (-1.0 / (releaseSec * sampleRate));
        reset();
    }

    void reset() { z0 = z1 = env = 0.0; }

    void setFilter (const Biquad& b) { bp = b; }

    void push (double x)
    {
        const double y = bp.b0 * x + z0;
        z0 = bp.b1 * x - bp.a1 * y + z1;
        z1 = bp.b2 * x - bp.a2 * y;
        const double a = std::abs (y);
        env = a > env ? atk * env + (1.0 - atk) * a : rel * env + (1.0 - rel) * a;
    }

    double levelDb() const { return 20.0 * std::log10 (env + 1e-9); }

    // Gain offset (dB) to apply: 0 below the threshold, then follows the overshoot
    // up to |range|, in the direction of range (negative = cut, positive = boost).
    double gainOffsetDb (double rangeDb, double thresholdDb) const
    {
        const double over = std::max (0.0, levelDb() - thresholdDb);
        return std::copysign (std::min (std::abs (rangeDb), over), rangeDb);
    }

private:
    Biquad bp;
    double z0 = 0, z1 = 0, env = 0, atk = 0.99, rel = 0.999;
};
} // namespace eq
