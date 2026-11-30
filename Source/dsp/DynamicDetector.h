#pragma once

#include "FilterDesign.h"

namespace eq
{
// Level detector of a dynamic band, in three stages:
//  1. band-pass filter tuned to the band (only the band's own frequencies trigger it);
//  2. level measurement:
//       Peak: instantaneous |x|
//       RMS : sqrt of the mean square over a fixed 10 ms window (a sine reads 3 dB
//             below its peak, as expected from RMS)
//     followed by a peak-hold that decays with the RELEASE time;
//  3. smoothing of that held level with the ATTACK time.
// So a steady sine reads its true peak (or RMS) level, a level rise is followed with
// the attack time constant and a level drop with the release time constant.
class DynamicDetector
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        atkMs = relMs = -1.0;   // force coefficient update
        setTimes (5.0, 80.0);
        msCoef = std::exp (-1.0 / (0.010 * sr));
        reset();
    }

    void reset() { z0 = z1 = meanSq = held = env = 0.0; }

    void setTimes (double attackMs, double releaseMs)
    {
        if (attackMs == atkMs && releaseMs == relMs) return;
        atkMs = attackMs; relMs = releaseMs;
        atk = std::exp (-1.0 / (std::max (0.01, attackMs)  * 0.001 * sr));
        rel = std::exp (-1.0 / (std::max (0.01, releaseMs) * 0.001 * sr));
    }

    void setRms (bool r) { rms = r; }

    void setFilter (const Biquad& b) { bp = b; }

    void push (double x)
    {
        const double y = bp.b0 * x + z0;
        z0 = bp.b1 * x - bp.a1 * y + z1;
        z1 = bp.b2 * x - bp.a2 * y;

        meanSq = msCoef * meanSq + (1.0 - msCoef) * y * y;        // always updated: switching mode is seamless
        const double level = rms ? std::sqrt (meanSq) : std::abs (y);
        held = std::max (level, held * rel);                       // instant rise, release-time fall
        env  = atk * env + (1.0 - atk) * held;                     // attack-time smoothing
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
    double sr = 44100.0, z0 = 0, z1 = 0, meanSq = 0, held = 0, env = 0;
    double atk = 0.99, rel = 0.999, msCoef = 0.99;
    double atkMs = -1.0, relMs = -1.0;
    bool rms = false;
};
} // namespace eq
