#pragma once

#include "../PluginProcessor.h"
#include "ShapeSelector.h"

// Controls of the selected band: shape buttons, slope / routing, frequency / gain / Q, and the
// dynamic EQ section (switch, detection, source, range, threshold, attack, release).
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
    juce::Rectangle<int> dynArea;
    juce::Label title, scWarning;
    juce::ToggleButton onBtn, dynOnBtn;
    juce::TextButton soloBtn, delBtn, scFilterBtn, fitBtn;
    float shownLevel = -200.0f;
    void showDetectorFilter();
    ShapeSelector shapes;
    void updateAccent();                // the controls take the colour of the band's frequency
    juce::Colour accent { theme::kAccent };
    juce::ComboBox stereoBox, detBox, srcBox;
    juce::Slider slope;                 // a bar with its value: 6 to 96 dB/oct, then Brickwall
    juce::Slider freq, gain, q, dyn, thr, atk, rel;
    juce::Label lFreq, lGain, lQ, lDyn, lThr, lAtk, lRel;

    std::unique_ptr<BA> onAtt, dynOnAtt;
    std::unique_ptr<CA> stereoAtt;
    std::unique_ptr<juce::ParameterAttachment> detAtt, srcAtt;   // a choice made by the user does more than set the parameter
    std::unique_ptr<SA> slopeAtt, freqAtt, gainAtt, qAtt, dynAtt, thrAtt, atkAtt, relAtt;
};
