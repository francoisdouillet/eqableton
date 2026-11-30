#pragma once

#include "FilterDesign.h"

// Routes a mono filter onto the channel a band is assigned to:
// both channels, left, right, mid ((L+R)/2) or side ((L-R)/2).
// Mid/Side is encoded and decoded per sample, so M/S bands can be freely mixed
// with L/R bands in the same instance.
namespace eq
{
// Signal the dynamic detector listens to, for a given routing mode.
inline double detectorInput (int mode, bool stereo, float l, float r)
{
    if (! stereo) return l;
    switch (mode)
    {
        case LeftOnly:  return l;
        case RightOnly: return r;
        case SideOnly:  return 0.5 * (l - r);
        default:        return 0.5 * ((double) l + r);
    }
}

// filter (channelIndex, x) -> y is called for each routed sample.
// channelIndex selects the filter state: 0 = left/mid, 1 = right/side.
template <typename FilterFn>
void route (int mode, float* l, float* r, int len, FilterFn&& filter)
{
    if (r == nullptr) // mono bus: right/side bands have nothing to act on
    {
        if (mode == RightOnly || mode == SideOnly) return;
        for (int i = 0; i < len; ++i) l[i] = (float) filter (0, l[i]);
        return;
    }

    switch (mode)
    {
        case LeftOnly:
            for (int i = 0; i < len; ++i) l[i] = (float) filter (0, l[i]);
            break;
        case RightOnly:
            for (int i = 0; i < len; ++i) r[i] = (float) filter (1, r[i]);
            break;
        case MidOnly:
            for (int i = 0; i < len; ++i)
            {
                const double m = filter (0, 0.5 * ((double) l[i] + r[i])), s = 0.5 * ((double) l[i] - r[i]);
                l[i] = (float) (m + s); r[i] = (float) (m - s);
            }
            break;
        case SideOnly:
            for (int i = 0; i < len; ++i)
            {
                const double m = 0.5 * ((double) l[i] + r[i]), s = filter (1, 0.5 * ((double) l[i] - r[i]));
                l[i] = (float) (m + s); r[i] = (float) (m - s);
            }
            break;
        default:
            for (int i = 0; i < len; ++i)
            {
                l[i] = (float) filter (0, l[i]);
                r[i] = (float) filter (1, r[i]);
            }
            break;
    }
}
} // namespace eq
