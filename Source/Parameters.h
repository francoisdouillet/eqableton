#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

constexpr int kNumBands = 24;

// Parameter IDs, names, ranges and text conversions.
// IDs are stable: changing them would break saved Ableton projects and automation.
namespace params
{
inline juce::String bandId (int band, const char* name) { return "b" + juce::String (band) + "_" + name; }

const juce::StringArray& typeNames();
const juce::StringArray& slopeNames();
const juce::StringArray& stereoNames();
const juce::StringArray& detectNames();   // dynamic detection: peak / RMS
const juce::StringArray& sourceNames();   // dynamic trigger: own track / external sidechain
const juce::StringArray& phaseModeNames(); // zero latency / natural / linear
const juce::StringArray& linearResNames(); // linear-phase FIR length (latency = half of it)
const juce::StringArray& characterNames(); // Clean / Gentle / Warm coloration

juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

// Direct, lock-free pointers to the parameter values of one band.
struct BandParams
{
    std::atomic<float>* used = nullptr, *on = nullptr, *type = nullptr, *freq = nullptr, *gain = nullptr,
                      *q = nullptr, *slope = nullptr, *stereo = nullptr, *dyn = nullptr, *thr = nullptr,
                      *dynOn = nullptr, *atk = nullptr, *rel = nullptr, *det = nullptr, *src = nullptr,
                      *scAuto = nullptr, *scFreq = nullptr, *scQ = nullptr, *specInt = nullptr;

    void attach (juce::AudioProcessorValueTreeState& s, int band);
};
} // namespace params
