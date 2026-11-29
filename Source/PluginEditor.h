#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"

class PrismLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PrismLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};

struct SpectrumAnalyzer
{
    static constexpr int order = 12, size = 1 << order;
    juce::dsp::FFT fft { order };
    juce::dsp::WindowingFunction<float> window { (size_t) size, juce::dsp::WindowingFunction<float>::hann, true };
    std::vector<float> ring    = std::vector<float> (size, 0.0f);
    std::vector<float> fftData = std::vector<float> (size * 2, 0.0f);
    std::vector<float> db      = std::vector<float> (size / 2 + 1, -120.0f);
    int writePos = 0, newSamples = 0;

    void pull (PrismEQProcessor::AnalyzerFifo&);
    void compute (double sampleRate);
};

class EQDisplay : public juce::Component, private juce::Timer
{
public:
    explicit EQDisplay (PrismEQProcessor&);
    ~EQDisplay() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;

    void setSelected (int b);
    int getSelected() const { return selected; }
    void deleteBand (int b);
    std::function<void (int)> onSelectionChanged;

private:
    void timerCallback() override;
    juce::Rectangle<float> plotArea() const;
    float freqToX (double f) const;
    double xToFreq (float x) const;
    float gainToY (double g) const;
    double yToGain (float y) const;
    float specToY (float db) const;
    double range() const;
    juce::Point<float> nodePos (int b) const;
    int hitNode (juce::Point<float>) const;
    int createBand (double freq, double gain);
    void setParam (int b, const char* name, float v);
    void gesture (int b, bool begin);
    void showBandMenu (int b);
    void computeCurves();
    void drawGrid (juce::Graphics&);
    void drawSpectrum (juce::Graphics&, const SpectrumAnalyzer&, juce::Colour);
    void drawReadout (juce::Graphics&, int b);

    PrismEQProcessor& proc;
    SpectrumAnalyzer pre, post;
    int selected = -1, hovered = -1, dragging = -1;
    float startFreq = 0, startGain = 0, startQ = 1;

    std::vector<double> colFreq;
    std::vector<float> total;
    std::array<std::vector<float>, kNumBands> bandCurve;
};

class BandPanel : public juce::Component
{
public:
    explicit BandPanel (PrismEQProcessor&);
    void setBand (int b);
    void refreshEnablement();
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onDelete;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    PrismEQProcessor& proc;
    int band = -1;
    juce::Label title;
    juce::ToggleButton onBtn;
    juce::TextButton delBtn;
    juce::ComboBox typeBox, slopeBox, stereoBox;
    juce::Slider freq, gain, q, dyn, thr;
    juce::Label lFreq, lGain, lQ, lDyn, lThr;

    std::unique_ptr<BA> onAtt;
    std::unique_ptr<CA> typeAtt, slopeAtt, stereoAtt;
    std::unique_ptr<SA> freqAtt, gainAtt, qAtt, dynAtt, thrAtt;
};

class PrismEQEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PrismEQEditor (PrismEQProcessor&);
    ~PrismEQEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    PrismEQProcessor& proc;
    PrismLookAndFeel lnf;
    EQDisplay display;
    BandPanel panel;
    juce::ComboBox analyzerBox, rangeBox;
    juce::Label analyzerLabel, rangeLabel;
    juce::Slider outSlider, scaleSlider;
    juce::Label outLabel, scaleLabel;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outAtt, scaleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> anaAtt, rangeAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismEQEditor)
};
