#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <memory>

namespace eq
{
// "Character" stage: analog-style coloration of the EQ correction only.
//
// The correction d = processed - reference (reference = the input, aligned in time) is what the
// EQ adds or removes. Only d goes through a soft saturation, so a flat EQ (or a band at 0 dB)
// stays perfectly clean, and the coloration grows with the amount of EQ and with the level.
// Only the saturation *error* (sat(d) - d: harmonics and a slight softening) is added back, after
// 2x oversampling (less aliasing) and a DC blocker; the processed signal itself is untouched.
//   0 = Clean (stage bypassed, bit-exact), 1 = Gentle (odd harmonics), 2 = Warm (more drive, + even harmonics)
// Modes switch through a 20 ms fade of the coloration (no click). No latency is added
// (the oversampling filters delay the small error signal by about a sample).
class Character
{
public:
    enum Mode { Clean = 0, Gentle = 1, Warm = 2 };

    void prepare (double sampleRate, int maxBlock);
    void reset();

    // out: processed signal (modified in place), ref: input aligned with it. R / refR may be null (mono).
    void process (float* outL, float* outR, const float* refL, const float* refR, int n, int requestedMode);

    // the waveshaper (public for the tests): unity slope at 0
    static double shape (int mode, double x);

private:
    std::unique_ptr<juce::dsp::Oversampling<float>> os;
    juce::AudioBuffer<float> diff;
    std::array<double, 2> hpX {}, hpY {};
    double hpA = 0.999;
    int mode = Clean;
    float mix = 0.0f, mixStep = 0.001f;
};
} // namespace eq
