#pragma once

#include "../PluginProcessor.h"
#include "SpectrumAnalyzer.h"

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
