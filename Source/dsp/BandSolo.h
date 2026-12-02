#pragma once

#include <cstring>
#include "FilterDesign.h"

namespace eq
{
// Which band to listen to in isolation (band < 0 = no solo).
struct SoloTarget
{
    int band = -1, type = Bell, mode = StereoBoth;
    double freq = 1000, q = 1;
};

// "Solo" / isolated listening: replaces the output by the part of the spectrum
// a band acts on, so you can hear what you are boosting or cutting.
//   Bell, Notch, Band pass, All pass -> band-pass around the band frequency (band Q)
//   Low shelf / Low cut              -> what lies below the frequency (24 dB/oct low-pass)
//   High shelf / High cut            -> what lies above the frequency (24 dB/oct high-pass)
//   Tilt                             -> not soloable (acts on the whole spectrum)
// Routing: the band's channel is heard on both speakers (Side as +S / -S).
// Switching solo on, off or to another band always fades (out, switch, in): no clicks.
class BandSolo
{
public:
    static constexpr double kFadeSeconds = 0.020;

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        step = 1.0 / (kFadeSeconds * sr);
        cur = SoloTarget();
        mix = 0.0;
        std::memset (z, 0, sizeof (z));
    }

    static bool soloable (int type) { return type != TiltShelf && type != FlatTilt; }

    bool isActive() const { return cur.band >= 0 && mix > 0.0; }

    void process (SoloTarget t, float* l, float* r, int n, double smoothA = 1.0)
    {
        const bool stereo = r != nullptr;
        if (! stereo && (t.mode == RightOnly || t.mode == SideOnly)) t.band = -1;
        if (t.band >= 0 && ! soloable (t.type)) t.band = -1;

        const bool sameKey = t.band == cur.band && (t.band < 0 || (t.type == cur.type && t.mode == cur.mode));
        if (! sameKey && mix <= 0.0)
        {
            // silent point reached: switch to the new target
            cur = t;
            std::memset (z, 0, sizeof (z));
            if (cur.band >= 0) redesign();
        }
        const double target = (sameKey && cur.band >= 0) ? 1.0 : 0.0;

        if (cur.band < 0 && mix <= 0.0) return;   // no solo: untouched (bit-exact)

        // smooth frequency / Q changes of the soloed band
        if (cur.band >= 0 && sameKey)
        {
            bool changed = false;
            if (std::abs (std::log (t.freq / cur.freq)) > 1e-5) { cur.freq *= std::pow (t.freq / cur.freq, smoothA); changed = true; }
            if (std::abs (std::log (t.q / cur.q)) > 1e-5)       { cur.q *= std::pow (t.q / cur.q, smoothA);          changed = true; }
            if (changed) redesign();
        }

        for (int i = 0; i < n; ++i)
        {
            mix = target > mix ? std::min (target, mix + step) : std::max (target, mix - step);
            const double inL = l[i], inR = stereo ? r[i] : inL;
            double sL, sR;
            switch (cur.mode)
            {
                case LeftOnly:  sL = sR = run (cas, z[0], inL); break;
                case RightOnly: sL = sR = run (cas, z[1], inR); break;
                case MidOnly:   sL = sR = run (cas, z[0], 0.5 * (inL + inR)); break;
                case SideOnly:  sL = run (cas, z[1], 0.5 * (inL - inR)); sR = -sL; break;
                default:        sL = run (cas, z[0], inL); sR = stereo ? run (cas, z[1], inR) : sL; break;
            }
            l[i] = (float) (inL + (sL - inL) * mix);
            if (stereo) r[i] = (float) (inR + (sR - inR) * mix);
        }

        if (mix <= 0.0 && ! sameKey && t.band < 0) cur = SoloTarget();   // fully faded out
    }

private:
    void redesign()
    {
        switch (cur.type)
        {
            case LowShelf: case LowCut:   cas = design (HighCut, cur.freq, 0.0, 0.7071, slopeFromIndex (3), sr); break;
            case HighShelf: case HighCut: cas = design (LowCut,  cur.freq, 0.0, 0.7071, slopeFromIndex (3), sr); break;
            default:                      cas = design (BandPass, cur.freq, 0.0, std::max (0.3, cur.q), slopeFromIndex (0), sr); break;
        }
    }

    double sr = 44100.0, step = 1.0, mix = 0.0;
    SoloTarget cur;
    Cascade cas;
    double z[2][maxSections][2] {};
};
} // namespace eq
