#include "EQBand.h"

namespace eq
{
void EQBand::Slot::processSample (double& l, double& r, bool stereo)
{
    if (bypass) return;
    if (! stereo)
    {
        if (mode != RightOnly && mode != SideOnly) l = run (cas, z[0], l);
        return;
    }
    switch (mode)
    {
        case LeftOnly:  l = run (cas, z[0], l); break;
        case RightOnly: r = run (cas, z[1], r); break;
        case MidOnly:
        {
            const double m = run (cas, z[0], 0.5 * (l + r)), s = 0.5 * (l - r);
            l = m + s; r = m - s;
            break;
        }
        case SideOnly:
        {
            const double m = 0.5 * (l + r), s = run (cas, z[1], 0.5 * (l - r));
            l = m + s; r = m - s;
            break;
        }
        default: l = run (cas, z[0], l); r = run (cas, z[1], r); break;
    }
}

bool EQBand::Slot::finite() const
{
    double sum = 0;
    for (auto& ch : z) for (auto& sec : ch) sum += sec[0] + sec[1];
    return std::isfinite (sum);
}

void EQBand::prepare (double sampleRate)
{
    sr = sampleRate;
    fadeStep = 1.0 / (kFadeSeconds * sr);
    detector.prepare (sr);
    cur = Slot();
    old = Slot();
    fade = 1.0;
    designedDyn = 0;
    type = layout = -1;
}

void EQBand::process (const BandSettings& s, float* l, float* r, int len, double a, const float* scL, const float* scR)
{
    // ---- structural changes -> crossfade (only one at a time) ----
    if (! fading())
    {
        const bool structural = ! cur.bypass && (s.type != type || slopeLayout (type, s.slope) != layout || s.mode != cur.mode);

        if (s.active && (cur.bypass || structural))
        {
            // fade in a fresh filter, from silence-free identity (band switched on)
            // or from the previous filter (type / slope / routing changed)
            old = cur;
            cur.clear();
            cur.bypass = false;
            cur.mode = s.mode;
            type = s.type; slope = s.slope.db; layout = slopeLayout (type, s.slope);
            freq = s.freq; gain = s.gainDb; q = s.q;
            detector.reset();
            designedDyn = 0;
            cur.cas = design (type, freq, gain, q, Slope (slope), sr);
            startFade();
        }
        else if (! s.active && ! cur.bypass)
        {
            // band switched off or deleted: fade out to identity
            old = cur;
            cur = Slot();
            designedDyn = 0;
            startFade();
        }
    }

    if (cur.bypass && ! fading())
        return; // band off: nothing to do

    const bool stereo = r != nullptr;
    bool redesign = false;

    if (! cur.bypass)
    {
        // One-pole smoothing towards the targets (log domain for frequency and Q)
        if (std::abs (std::log (s.freq / freq)) > 1e-5) { freq *= std::pow (s.freq / freq, a); redesign = true; }
        if (std::abs (s.gainDb - gain) > 1e-4)          { gain += (s.gainDb - gain) * a;       redesign = true; }
        if (std::abs (std::log (s.q / q)) > 1e-5)       { q *= std::pow (s.q / q, a);           redesign = true; }

        // same layout only: anything else goes through the crossfade above (or waits for the current one)
        if (std::abs (s.slope.db - slope) > 1e-4 && s.type == type && slopeLayout (type, s.slope) == layout) { slope += (s.slope.db - slope) * a; redesign = true; }

        // ---- dynamic gain ----
        double dyn = 0.0;
        detecting = s.dynOn && hasGain (type);
        if (detecting)
        {
            detector.setTimes (s.attackMs, s.releaseMs);
            detector.setRms (s.rms);
            // detector ("side-chain") filter: follows the band, or manual frequency / width
            detector.setFilter (s.scAuto ? design (BandPass, freq, 0.0, type == Bell ? q : 0.7, kSlope12, sr).s[0]
                                         : design (BandPass, s.scFreq, 0.0, s.scQ, kSlope12, sr).s[0]);
            if (s.external)
            {
                // external trigger: same routing logic applied to the sidechain signal
                for (int i = 0; i < len; ++i)
                {
                    const float sl = scL != nullptr ? scL[i] : 0.0f;
                    const float sr2 = scR != nullptr ? scR[i] : sl;
                    detector.push (detectorInput (cur.mode, true, sl, sr2));
                }
            }
            else
            {
                for (int i = 0; i < len; ++i)
                    detector.push (detectorInput (cur.mode, stereo, l[i], stereo ? r[i] : l[i]));
            }
            if (std::abs (s.dynRangeDb) > 0.05) dyn = detector.gainOffsetDb (s.dynRangeDb, s.dynThresholdDb);
        }
        else
        {
            detector.reset();
            // dynamics just switched off (or handed to the spectral stage): glide the last
            // correction back to 0 instead of dropping it in one step (no click)
            dyn = std::abs (designedDyn) > 1e-3 ? designedDyn * (1.0 - a) : 0.0;
        }

        if (std::abs (dyn - designedDyn) > 1e-3) redesign = true;
        if (redesign)
        {
            cur.cas = design (type, freq, gain + dyn, q, Slope (slope), sr);
            designedDyn = dyn;
        }
    }

    // ---- filtering ----
    if (! fading())
    {
        route (cur.mode, l, r, len, [this] (int ch, double x) { return run (cur.cas, cur.z[ch], x); });
    }
    else
    {
        for (int i = 0; i < len; ++i)
        {
            const double inL = l[i], inR = stereo ? r[i] : 0.0;
            double oL = inL, oR = inR, nL = inL, nR = inR;
            old.processSample (oL, oR, stereo);
            cur.processSample (nL, nR, stereo);
            fade = std::min (1.0, fade + fadeStep);
            l[i] = (float) (oL + (nL - oL) * fade);
            if (stereo) r[i] = (float) (oR + (nR - oR) * fade);
        }
    }

    // Safety net: if a state ever became non-finite, restart instead of outputting NaN forever.
    if (! cur.finite() || ! old.finite())
    {
        cur.clear(); old.clear(); detector.reset();
        for (int i = 0; i < len; ++i) { l[i] = 0.0f; if (r != nullptr) r[i] = 0.0f; }
    }
}
} // namespace eq
