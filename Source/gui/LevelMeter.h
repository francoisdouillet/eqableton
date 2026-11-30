#pragma once

#include "../PluginProcessor.h"

// Output level meter (L/R peak bars, -60..+6 dBFS) with a peak-hold readout.
// Click the readout to reset it. Reads the processor's peaks 30 times per second.
class LevelMeter : public juce::Component, public juce::SettableTooltipClient, private juce::Timer
{
public:
    explicit LevelMeter (PrismEQProcessor&);
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    float dbToY (float db, juce::Rectangle<float> area) const;

    PrismEQProcessor& proc;
    std::array<float, 2> levelDb { { -100.0f, -100.0f } };
    float holdDb = -100.0f;
    static constexpr float kMinDb = -60.0f, kMaxDb = 6.0f;
};
