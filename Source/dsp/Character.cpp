#include "Character.h"

namespace eq
{
double Character::shape (int m, double x)
{
    if (m == Gentle)
    {
        // symmetric soft saturation: odd harmonics only, very light at normal levels
        constexpr double k = 0.8;
        return std::tanh (k * x) / k;
    }
    if (m == Warm)
    {
        // more drive and a slight asymmetry: adds even harmonics (2nd) too; slope normalised to 1 at 0
        constexpr double k = 1.6, b = 0.08;
        const double tb = std::tanh (k * b);
        return (std::tanh (k * (x + b)) - tb) / (k * (1.0 - tb * tb));
    }
    return x;
}

void Character::prepare (double sampleRate, int maxBlock)
{
    os = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, false);
    os->initProcessing ((size_t) maxBlock);
    diff.setSize (2, maxBlock);
    hpA = std::exp (-2.0 * juce::MathConstants<double>::pi * 10.0 / sampleRate);   // DC blocker, 10 Hz
    mixStep = (float) (1.0 / (0.02 * sampleRate));
    reset();
}

void Character::reset()
{
    if (os != nullptr) os->reset();
    hpX.fill (0.0); hpY.fill (0.0);
    mix = 0.0f;
    mode = Clean;
}

void Character::process (float* outL, float* outR, const float* refL, const float* refR, int n, int requested)
{
    if (os == nullptr || n <= 0) return;

    // a mode change fades the current coloration out, then switches
    if (requested != mode && mix <= 0.0f)
    {
        mode = requested;
        os->reset();                        // no leftover from an earlier use
        hpX.fill (0.0); hpY.fill (0.0);
    }
    const float target = (mode != Clean && mode == requested) ? 1.0f : 0.0f;
    if (mode == Clean && mix <= 0.0f) return;   // clean: the signal is not touched at all

    n = juce::jmin (n, diff.getNumSamples());
    float* out[2] = { outL, outR };
    const float* ref[2] = { refL, refR };
    for (int ch = 0; ch < 2; ++ch)
    {
        float* d = diff.getWritePointer (ch);
        if (out[ch] == nullptr || ref[ch] == nullptr) { juce::FloatVectorOperations::clear (d, n); continue; }
        for (int i = 0; i < n; ++i) d[i] = out[ch][i] - ref[ch][i];
    }

    // saturation error, computed at twice the sample rate
    juce::dsp::AudioBlock<float> block (diff.getArrayOfWritePointers(), 2, (size_t) n);
    auto up = os->processSamplesUp (block);
    for (size_t ch = 0; ch < up.getNumChannels(); ++ch)
    {
        float* u = up.getChannelPointer (ch);
        for (size_t i = 0; i < up.getNumSamples(); ++i)
            u[i] = (float) (shape (mode, u[i]) - u[i]);
    }
    os->processSamplesDown (block);

    const float startMix = mix;
    for (int ch = 0; ch < 2; ++ch)
    {
        if (out[ch] == nullptr) continue;
        const float* e = diff.getReadPointer (ch);
        double x1 = hpX[(size_t) ch], y1 = hpY[(size_t) ch];
        float m = startMix;
        for (int i = 0; i < n; ++i)
        {
            const double y = hpA * (y1 + e[i] - x1);   // remove the DC an asymmetric curve creates
            x1 = e[i]; y1 = y;
            m = target > m ? juce::jmin (target, m + mixStep) : juce::jmax (target, m - mixStep);
            out[ch][i] += (float) (m * y);
        }
        hpX[(size_t) ch] = x1; hpY[(size_t) ch] = std::isfinite (y1) ? y1 : 0.0;
        mix = m;
    }
}
} // namespace eq
