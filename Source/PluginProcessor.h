#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/FilterDesign.h"
#include "dsp/EQBand.h"
#include "dsp/AnalyzerFifo.h"
#include "dsp/BandSolo.h"

class PrismEQProcessor : public juce::AudioProcessor
{
public:
    // Saved in every project. Increase when the state format changes and handle
    // older versions in setStateInformation.
    //  1 = PrismEQ 1.0.0 (no version tag)
    //  2 = adds "input" and "bypass" parameters, All Pass band type
    //  3 = dynamic EQ: per-band on/off, attack, release, detection, source (sidechain bus)
    static constexpr int kStateVersion = 3;

    PrismEQProcessor();
    ~PrismEQProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    // Our own bypass parameter is the one the host's on/off button drives,
    // so bypassing goes through the same click-free crossfade.
    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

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

    // Shortcuts used by the GUI
    static juce::String pid (int band, const char* name) { return params::bandId (band, name); }
    static const juce::StringArray& typeNames()   { return params::typeNames(); }
    static const juce::StringArray& slopeNames()  { return params::slopeNames(); }
    static const juce::StringArray& stereoNames() { return params::stereoNames(); }

    juce::AudioProcessorValueTreeState apvts;

    using BandParams = params::BandParams;
    std::array<BandParams, kNumBands> bp;
    std::atomic<float>* outGain = nullptr, *inGain = nullptr, *bypass = nullptr,
                      *gainScale = nullptr, *analyzerMode = nullptr, *displayRange = nullptr;

    // Analyzer data: audio thread -> GUI, lock-free
    using AnalyzerFifo = eq::AnalyzerFifo;
    AnalyzerFifo preFifo, postFifo;
    std::atomic<bool> analyzerActive { false };
    std::array<std::atomic<float>, kNumBands> dynGainDb;
    std::atomic<double> currentSampleRate { 44100.0 };

    // Band listened to in isolation (-1 = none). GUI state only: not automatable,
    // not saved in the project (a project must never reopen in solo).
    std::atomic<int> soloBand { -1 };

    // True while the host feeds the sidechain input (GUI warns when a band needs it).
    std::atomic<bool> sidechainConnected { false };

    // Output peak (linear) per channel since the GUI last read it (GUI uses exchange (0)).
    std::array<std::atomic<float>, 2> outPeak { { 0.0f, 0.0f } };

private:
    void processChunk (juce::AudioBuffer<float>&, const float* scL, const float* scR, bool forceBypass);
    void process (juce::AudioBuffer<float>&, bool forceBypass);
    void pushAnalyzer (AnalyzerFifo&, const float* L, const float* R, int n);

    juce::AudioProcessorParameter* bypassParam = nullptr;
    std::array<eq::EQBand, kNumBands> bands;
    eq::BandSolo solo;
    double sr = 44100.0;
    juce::SmoothedValue<float> outSmooth, inSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassMix;  // 0 = processed, 1 = dry
    juce::AudioBuffer<float> dry;   // allocated in prepareToPlay, never on the audio thread
    static constexpr int kSub = 32;         // parameters are re-read every 32 samples
    static constexpr int kMaxChunk = 2048;  // host blocks are processed in chunks of this size

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismEQProcessor)
};
