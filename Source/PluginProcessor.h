#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <cstring>
#include "FilterDesign.h"

constexpr int kNumBands = 24;

class PrismEQProcessor : public juce::AudioProcessor
{
public:
    PrismEQProcessor();
    ~PrismEQProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PrismEQ"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    static juce::String pid (int band, const char* name) { return "b" + juce::String (band) + "_" + name; }
    static const juce::StringArray& typeNames();
    static const juce::StringArray& slopeNames();
    static const juce::StringArray& stereoNames();

    juce::AudioProcessorValueTreeState apvts;

    struct BandParams
    {
        std::atomic<float>* used = nullptr, *on = nullptr, *type = nullptr, *freq = nullptr, *gain = nullptr,
                          *q = nullptr, *slope = nullptr, *stereo = nullptr, *dyn = nullptr, *thr = nullptr;
    };
    std::array<BandParams, kNumBands> bp;
    std::atomic<float>* outGain = nullptr, *gainScale = nullptr, *analyzerMode = nullptr, *displayRange = nullptr;

    struct AnalyzerFifo
    {
        static constexpr int capacity = 1 << 15;
        juce::AbstractFifo fifo { capacity };
        std::vector<float> buf = std::vector<float> (capacity, 0.0f);

        void push (const float* d, int n)
        {
            int s1, z1, s2, z2;
            fifo.prepareToWrite (n, s1, z1, s2, z2);
            if (z1 > 0) std::memcpy (buf.data() + s1, d, sizeof (float) * (size_t) z1);
            if (z2 > 0) std::memcpy (buf.data() + s2, d + z1, sizeof (float) * (size_t) z2);
            fifo.finishedWrite (z1 + z2);
        }
        int pull (float* d, int maxN)
        {
            int s1, z1, s2, z2;
            fifo.prepareToRead (maxN, s1, z1, s2, z2);
            if (z1 > 0) std::memcpy (d, buf.data() + s1, sizeof (float) * (size_t) z1);
            if (z2 > 0) std::memcpy (d + z1, buf.data() + s2, sizeof (float) * (size_t) z2);
            fifo.finishedRead (z1 + z2);
            return z1 + z2;
        }
    };
    AnalyzerFifo preFifo, postFifo;
    std::atomic<bool> analyzerActive { false };
    std::array<std::atomic<float>, kNumBands> dynGainDb;
    std::atomic<double> currentSampleRate { 44100.0 };

private:
    struct BandState
    {
        eq::Cascade cas;
        double z[2][eq::maxSections][2] {};
        double dz[2] {};
        double env = 0, freq = 1000, gain = 0, q = 1, designedDyn = 0;
        int type = -1, slope = -1, mode = -1;
        bool active = false;

        void reset()
        {
            std::memset (z, 0, sizeof (z));
            dz[0] = dz[1] = 0;
            env = 0;
            designedDyn = 0;
        }
    };

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void processBand (int b, float* l, float* r, int len, float scale, double smoothA);
    void pushAnalyzer (AnalyzerFifo&, const float* L, const float* R, int n);

    std::array<BandState, kNumBands> bands;
    double sr = 44100.0;
    double atkCoef = 0.99, relCoef = 0.999;
    juce::SmoothedValue<float> outSmooth;
    static constexpr int kSub = 32;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismEQProcessor)
};
