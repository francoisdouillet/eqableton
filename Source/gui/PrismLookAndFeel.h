#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

class PrismLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PrismLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;
};
