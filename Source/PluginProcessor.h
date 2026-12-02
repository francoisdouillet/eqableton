#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "dsp/FilterDesign.h"
#include "dsp/EQBand.h"
#include "dsp/AnalyzerFifo.h"
#include "dsp/BandSolo.h"
#include "dsp/PhaseFIR.h"
#include "dsp/DelayLine.h"
#include "dsp/SpectralDynamics.h"
#include "dsp/Character.h"
#include <juce_dsp/juce_dsp.h>
#include "PresetManager.h"
#include "UndoHistory.h"
#include "InstanceHub.h"
#include "dsp/SpectrumAnalyzer.h"
#include "dsp/CollisionMeter.h"

class PrismEQProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    // Saved in every project. Increase when the state format changes and handle
    // older versions in setStateInformation.
    //  1 = PrismEQ 1.0.0 (no version tag)
    //  2 = adds "input" and "bypass" parameters, All Pass band type
    //  3 = dynamic EQ: per-band on/off, attack, release, detection, source (sidechain bus)
    //  4 = "autogain" and "invert" (phase) parameters
    //  5 = "phasemode" (zero latency / natural / linear) and "linres" parameters
    //  6 = per-band detector filter (scauto, scfreq, scq); Flat Tilt type, Brickwall slope
    //  7 = spectral dynamics ("Spectral" detection choice, "specint" intensity)
    //  8 = "character" parameter (Clean / Gentle / Warm coloration)
    //  9 = "slope" is continuous (dB/oct) instead of a step index, and acts on all shapes
    static constexpr int kStateVersion = 9;

    PrismEQProcessor();
    ~PrismEQProcessor() override;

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

    // Factory presets are exposed to the host as programs (index 0 = "Initialiser").
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // Presets (message thread): the complete state as XML, and loading one back
    // (same path as reopening a project: version migration included).
    std::unique_ptr<juce::XmlElement> stateToXml();
    void loadStateXml (const juce::XmlElement& xml);
    void applyFactoryPreset (int index);
    juce::String getPresetName() const { return apvts.state.getProperty ("presetName", "").toString(); }
    void setPresetName (const juce::String& n) { apvts.state.setProperty ("presetName", n, nullptr); }

    // Undo / redo of edits made in the plugin window (message thread). Snapshots are taken
    // automatically when an edit gesture starts; call captureUndo() before a programmatic
    // change (preset load, A/B switch). Bypass and display choices are never undone.
    void captureUndo();
    void undo();
    void redo();
    bool canUndo() const { return history.canUndo(); }
    bool canRedo() const { return history.canRedo(); }

    // A/B comparison: two complete settings; the inactive one is kept in memory.
    void toggleAB();
    void copyToOtherSlot();            // current settings -> the inactive slot
    char activeSlot() const { return slotIsB ? 'B' : 'A'; }

    // Shortcuts used by the GUI
    static juce::String pid (int band, const char* name) { return params::bandId (band, name); }
    static const juce::StringArray& typeNames()   { return params::typeNames(); }
    static const juce::StringArray& slopeNames()  { return params::slopeNames(); }
    static const juce::StringArray& stereoNames() { return params::stereoNames(); }

    juce::AudioProcessorValueTreeState apvts;

    using BandParams = params::BandParams;
    std::array<BandParams, kNumBands> bp;
    std::atomic<float>* outGain = nullptr, *inGain = nullptr, *bypass = nullptr, *autoGain = nullptr, *invert = nullptr,
                      *gainScale = nullptr, *analyzerMode = nullptr, *displayRange = nullptr;

    // Analyzer data: audio thread -> GUI, lock-free
    using AnalyzerFifo = eq::AnalyzerFifo;
    AnalyzerFifo preFifo, postFifo, scFifo;   // scFifo: external sidechain, for its spectrum

    // Strongest dynamic correction (dB, by absolute value) of each band since the GUI last
    // read it (exchange (0)): lets the GUI draw every dip, even between its frames.
    std::array<std::atomic<float>, kNumBands> dynHoldDb;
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

    // Auto gain: level correction (dB) that cancels the loudness change of the static EQ curve,
    // recomputed on the message thread whenever the bands change (see timerCallback).
    std::atomic<float> autoGainDb { 0.0f };
    static float computeAutoGainDb (const std::array<BandParams, kNumBands>&, float gainScale, double sampleRate);

    // Phase mode actually running (0 zero latency, 1 natural, 2 linear) and its latency (samples).
    int getActivePhaseMode() const { return pubMode.load(); }
    int getActiveLatency() const   { return pubLatency.load(); }
    bool isSpectralActive() const  { return pubSpectral.load(); }
    eq::SpectralDynamics spectral;   // public for the GUI (reads displayGainDb only)

    // ---- Dynamic bands that work from the first click (message thread, DynamicHelper.cpp) ----
    void dynamicTurnedOn (int band);               // the user switched "Dynamique" on
    void chooseSource (int band, bool sidechain);  // the user picked what triggers the band
    void chooseDetection (int band, int detection);
    void fitThreshold (int band);                  // set the threshold from the next 2.5 s of sound
    enum class DynamicState { off, ok, noRange, noSidechain, silentSidechain, fitting, belowThreshold };
    DynamicState dynamicState (int band) const;    // why a dynamic band does nothing, if it does nothing
    bool sidechainHeard() const { return ticks - scHeardAt < 60; }      // sound within the last 3 s
    bool listensToEverything (int band) const;
    // Highest level (dBFS) read by the detector of each band since the GUI last asked (exchange (-200))
    std::array<std::atomic<float>, kNumBands> detPeakDb;

    // ---- Other instances of the project (message thread) ----
    juce::SharedResourcePointer<InstanceHub> hub;
    // Name shown to the other instances: the one typed by the user (saved with the project), else the
    // track name when the host gives it, else "PrismEQ 3".
    juce::String getInstanceName() const;
    void setInstanceName (const juce::String&);          // empty = back to the automatic name
    void updateTrackProperties (const TrackProperties&) override;
    // Spectrum of the output (smoothed), kept up to date by every instance while a window compares the tracks
    eq::SpectrumAnalyzer shared;
    eq::CollisionMeter::Levels sharedLevels() const;

private:
    void setPlain (int band, const char* name, float value);
    void updateDetectorZone (int band);
    void updateDynamicHelper();
    struct Fit { int ticksLeft = 0, listening = 0; float peakDb = -200.0f, thresholdAtStart = 0.0f; };
    std::array<Fit, kNumBands> fits {};
    std::array<std::atomic<float>, kNumBands> detFitDb;       // like detPeakDb, read by the threshold fitting
    std::atomic<float> scPeak { 0.0f };
    int scHeardAt = -1000;
    std::array<int, kNumBands> detHeardAt {}, overAt {};

    juce::String automaticName() const;
    int instanceNumber = 0;
    juce::String trackName;                              // guarded by trackNameLock (hosts may set it from any thread)
    juce::CriticalSection trackNameLock;
    AnalyzerFifo shareFifo;

    // ---- Natural / Linear phase engine ----
    // The message thread designs the FIR kernels (PhaseFIR) whenever the bands change and
    // hands them to the convolution engines (wait-free, crossfaded by JUCE). A change of
    // mode or resolution is "published" with a new serial; the audio thread then fades the
    // processed signal out (15 ms), switches mode / latency / delays, and fades back in.
    void updatePhaseEngine (bool force);
    juce::dsp::ConvolutionMessageQueue convQueue { 64 };   // must outlive the convolutions below
    std::unique_ptr<juce::dsp::Convolution> convDirect, convCross;
    juce::AudioBuffer<float> crossBuf;
    eq::DelayLine dryDelay, scDelay;
    std::vector<float> lastFirKey;                 // message thread: what the loaded kernels were built from
    int lastCrossAt = 0, ticks = 0;                // message thread: keeps cross conv alive briefly after use
    std::atomic<int> pubMode { 0 }, pubLatency { 0 }, pubSerial { 0 }, pubFirLatency { 0 };
    std::atomic<bool> pubSpectral { false };
    std::atomic<bool> crossActive { false };
    int activeMode = 0, activeLatency = 0, activeSerial = 0;   // audio thread
    int activeFirLatency = 0;                                   // audio thread: latency of the FIR part only
    bool activeSpectral = false;                                // audio thread
    std::array<eq::SpectralDynamics::Band, eq::SpectralDynamics::maxBands> specBands {};
    bool switching = false;                                     // audio thread
    int holdSilence = 0;                                        // audio thread: samples to stay muted after a switch
    int awaitKernel = 0;                                        // audio thread: samples left to wait for the new FIR kernel
    std::atomic<int> pubIrSize { 0 }, pubCrossIrSize { 0 };     // length of the kernels to wait for (0 = none)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeFade;

private:
    void processChunk (juce::AudioBuffer<float>&, float* scL, float* scR, bool forceBypass);
    void process (juce::AudioBuffer<float>&, bool forceBypass);
    void pushAnalyzer (AnalyzerFifo&, const float* L, const float* R, int n);

    juce::AudioProcessorParameter* bypassParam = nullptr;
    int currentProgram = 0;
    void timerCallback() override;   // auto gain update (20 Hz, message thread)
    // dB -> linear gain, exactly 1 at (numerically) 0 dB: hosts may send 0 dB with a tiny
    // rounding error, which must not alter the signal at all ("no unrequested processing").
    static float unityGain (float db) { return std::abs (db) < 1e-3f ? 1.0f : juce::Decibels::decibelsToGain (db); }

    float outputTarget() const
    {
        float g = unityGain (outGain->load());
        if (autoGain->load() > 0.5f) g *= juce::Decibels::decibelsToGain (autoGainDb.load());
        return invert->load() > 0.5f ? -g : g;
    }

    // edit gestures from the plugin window -> undo snapshots
    struct GestureListener : juce::AudioProcessorListener
    {
        explicit GestureListener (PrismEQProcessor& o) : owner (o) {}
        void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
        void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails&) override {}
        void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { owner.captureUndo(); }
        PrismEQProcessor& owner;
    } gestureListener { *this };
    UndoHistory history;
    bool applyingSnapshot = false;
    UndoHistory::Snapshot snapshot() const;
    void applySnapshot (const UndoHistory::Snapshot&);
    std::unique_ptr<juce::XmlElement> otherSlot;
    bool slotIsB = false;
    void applyStateTree (const juce::ValueTree& tree);
    void resetToDefaults();
    std::array<eq::EQBand, kNumBands> bands;
    eq::BandSolo solo;
    eq::Character character;                 // "Caractere": coloration of the EQ correction
    juce::AudioBuffer<float> charRef;        // its reference: the input, aligned with the processed signal
    std::atomic<float>* characterMode = nullptr;
    double sr = 44100.0;
    juce::SmoothedValue<float> outSmooth, inSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassMix;  // 0 = processed, 1 = dry
    juce::AudioBuffer<float> dry;   // allocated in prepareToPlay, never on the audio thread
    static constexpr int kSub = 32;         // parameters are re-read every 32 samples
    static constexpr int kMaxChunk = 2048;  // host blocks are processed in chunks of this size

    JUCE_DECLARE_WEAK_REFERENCEABLE (PrismEQProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismEQProcessor)
};
