#pragma once

#include "../PluginProcessor.h"

class BandPanel : public juce::Component
{
public:
    explicit BandPanel (PrismEQProcessor&);
    void setBand (int b);
    void refreshEnablement();
    void setSelectionCount (int n);   // > 1: title shows how many bands are selected
    void paint (juce::Graphics&) override;
    void resized() override;
    std::function<void()> onDelete;

private:
    using SA = juce::AudioProcessorValueTreeState::SliderAttachment;
    using CA = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using BA = juce::AudioProcessorValueTreeState::ButtonAttachment;

    PrismEQProcessor& proc;
    int band = -1, selCount = 0;
    juce::Label title;
    juce::ToggleButton onBtn;
    juce::TextButton soloBtn, delBtn;
    juce::ComboBox typeBox, slopeBox, stereoBox;
    juce::Slider freq, gain, q, dyn, thr;
    juce::Label lFreq, lGain, lQ, lDyn, lThr;

    std::unique_ptr<BA> onAtt;
    std::unique_ptr<CA> typeAtt, slopeAtt, stereoAtt;
    std::unique_ptr<SA> freqAtt, gainAtt, qAtt, dynAtt, thrAtt;
};
