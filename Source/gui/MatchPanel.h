#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// EQ Match controls, shown over the EQ graph. Pure UI: the EQDisplay owns the analysis,
// reacts to the callbacks and feeds back the status texts.
class MatchPanel : public juce::Component
{
public:
    MatchPanel();

    std::function<void (bool)> onLearnReference, onLearnSource;   // start / stop listening
    std::function<void()> onPropose, onApply, onCancel, onClose, onSourceChanged;

    int referenceSource() const { return refSourceBox.getSelectedId() - 1; }   // 0 = sidechain, 1 = this track
    void setReferenceSource (int s) { refSourceBox.setSelectedId (s + 1, juce::dontSendNotification); }
    double amount() const { return amountSlider.getValue() / 100.0; }
    int maxBands() const { return (int) maxBandsSlider.getValue(); }

    void setLearning (bool reference, bool source);
    void setStatus (const juce::String& referenceText, const juce::String& sourceText, bool canPropose, bool hasProposal);

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    juce::Label title, refLabel, srcLabel, refStatus, srcStatus, amountLabel, bandsLabel, info;
    juce::ComboBox refSourceBox;
    juce::TextButton learnRefBtn, learnSrcBtn, proposeBtn, applyBtn, cancelBtn, closeBtn;
    juce::Slider amountSlider, maxBandsSlider;
};
