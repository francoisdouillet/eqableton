// Quick sanity check of the filter design: prints magnitude at key frequencies
// and runs an impulse through the 96 dB/oct cascade to check stability.
#include "../Source/dsp/FilterDesign.h"
#include <cstdio>

int main()
{
    const double sr = 48000;
    auto show = [&] (const char* name, int type, double f, double g, double q, int slope, std::initializer_list<double> fs)
    {
        auto c = eq::design (type, f, g, q, slope, sr);
        std::printf ("%-28s", name);
        for (double x : fs) std::printf ("  %7.0fHz:%7.2f", x, eq::magnitudeDb (c, x, sr));
        std::printf ("\n");
    };
    show ("Bell 1k +6 Q1",          eq::Bell,      1000, 6, 1, 0,      { 100, 1000, 10000 });
    show ("LowShelf 200 +6",        eq::LowShelf,  200, 6, 0.707, 0,   { 20, 200, 5000 });
    show ("HighShelf 5k -6",        eq::HighShelf, 5000, -6, 0.707, 0, { 100, 5000, 20000 });
    show ("Tilt 1k +6",             eq::TiltShelf, 1000, 6, 0.707, 0,  { 20, 1000, 20000 });
    show ("LowCut 100 12dB",        eq::LowCut,    100, 0, 0.707, 1,   { 50, 100, 1000 });
    show ("LowCut 100 24dB",        eq::LowCut,    100, 0, 0.707, 3,   { 50, 100, 1000 });
    show ("LowCut 100 18dB",        eq::LowCut,    100, 0, 0.707, 2,   { 50, 100, 1000 });
    show ("HighCut 1k 96dB",        eq::HighCut,   1000, 0, 0.707, 7,  { 100, 1000, 2000 });
    show ("HighCut 1k 6dB",         eq::HighCut,   1000, 0, 0.707, 0,  { 100, 1000, 2000 });
    show ("Notch 1k",               eq::Notch,     1000, 0, 4, 0,      { 500, 1000, 2000 });
    show ("BandPass 1k",            eq::BandPass,  1000, 0, 1, 0,      { 100, 1000, 10000 });

    // stability: impulse through 96 dB/oct low cut at 20 Hz
    auto c = eq::design (eq::LowCut, 20, 0, 2.0, 7, sr);
    double z[eq::maxSections][2] {};
    double peak = 0, tail = 0;
    for (int i = 0; i < 200000; ++i)
    {
        double y = eq::run (c, z, i == 0 ? 1.0 : 0.0);
        peak = std::max (peak, std::abs (y));
        if (i > 190000) tail = std::max (tail, std::abs (y));
    }
    std::printf ("96dB LowCut 20Hz impulse: peak %.4f, tail %.3e (should be ~0)\n", peak, tail);
    return 0;
}
