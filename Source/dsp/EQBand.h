#pragma once

#include <cstring>
#include "FilterDesign.h"
#include "DynamicDetector.h"
#include "StereoRouter.h"

namespace eq
{
// Target settings of one band, read from the parameters once per sub-block.
struct BandSettings
{
    bool active = false;          // band exists and is switched on
    int type = Bell, mode = StereoBoth;
    Slope slope = kSlope12;
    double freq = 1000, gainDb = 0, q = 1;

    // dynamic EQ
    bool dynOn = false;
    double dynRangeDb = 0, dynThresholdDb = -30;
    double attackMs = 5, releaseMs = 80;
    bool rms = false;        // detection: peak (false) or RMS (true)
    bool external = false;   // trigger: own signal (false) or external sidechain (true)
    bool scAuto = true;      // detector filter follows the band (true) or uses scFreq / scQ
    double scFreq = 1000, scQ = 1;
};

// One EQ band: parameter smoothing, coefficient updates, dynamic gain and
// stereo routing. Real-time safe: no allocation, no locks.
//
// Click-free structural changes: frequency, gain, Q and slope (between two whole orders)
// are smoothed, but a change of filter type, order, routing or on/off cannot be smoothed (the filter
// structure changes). For those, the band keeps the previous filter running
// and crossfades from its output to the new filter's output over kFadeSeconds.
// Changes arriving during a crossfade are applied when it ends (<= 20 ms later).
class EQBand
{
public:
    static constexpr double kFadeSeconds = 0.020;

    void prepare (double sampleRate);

    // Processes len samples in place (r == nullptr for a mono bus).
    // smoothA = one-pole smoothing factor for this sub-block.
    // scL / scR = external sidechain (nullptr when the host has not connected one);
    // a band set to "external" with no sidechain connected stays static (no trigger).
    void process (const BandSettings& s, float* l, float* r, int len, double smoothA,
                  const float* scL = nullptr, const float* scR = nullptr);

    // Current dynamic gain offset in dB (for the GUI).
    double currentDynamicDb() const { return cur.bypass ? 0.0 : designedDyn; }

    // Level the detector reads right now (dBFS), -200 when the band is not dynamic.
    double currentDetectorDb() const { return detecting && ! cur.bypass ? detector.levelDb() : -200.0; }

private:
    // A filter instance: coefficients + per-channel state + routing.
    // bypass = identity (used to fade a band in or out).
    struct Slot
    {
        Cascade cas;
        double z[2][maxSections][2] {};
        int mode = StereoBoth;
        bool bypass = true;

        void clear() { std::memset (z, 0, sizeof (z)); }
        void processSample (double& l, double& r, bool stereo);
        bool finite() const;
    };

    void startFade() { fade = 0.0; }
    bool fading() const { return fade < 1.0; }

    double sr = 44100.0, fadeStep = 1.0;
    Slot cur, old;
    double fade = 1.0;            // 0 -> 1 during a crossfade from old to cur
    DynamicDetector detector;
    bool detecting = false;
    double freq = 1000, gain = 0, q = 1, designedDyn = 0;
    int type = -1, layout = -1;   // layout: see slopeLayout()
    double slope = 12;
};
} // namespace eq
