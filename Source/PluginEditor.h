#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "gui/PrismLookAndFeel.h"
#include "gui/EQDisplay.h"
#include "gui/BandPanel.h"
#include "gui/LevelMeter.h"
#include "gui/DevSnapshot.h"
#include "gui/IconButton.h"

class PrismEQEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PrismEQEditor (PrismEQProcessor&);
    ~PrismEQEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void showPresetMenu();
    void askPresetName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> onOk);
    void saveUserPreset (const juce::String& name);
    void refreshPresetButton();
    void layoutLeftTools();
    bool keyPressed (const juce::KeyPress&) override;

    PresetManager presets;
    juce::Rectangle<int> leftToolsArea;
    IconButton undoBtn { IconButton::Icon::Undo }, redoBtn { IconButton::Icon::Redo };
    juce::TextButton abBtn, copyAbBtn;

    PrismEQProcessor& proc;
    PrismLookAndFeel lnf;
    EQDisplay display;
    BandPanel panel;
    LevelMeter meter;
    juce::TooltipWindow tooltips { this, 700 };
    juce::ComboBox analyzerBox, rangeBox;
    juce::Label analyzerLabel, rangeLabel;
    juce::Slider inSlider, outSlider, scaleSlider;
    juce::Label inLabel, outLabel, scaleLabel;
    juce::ToggleButton bypassBtn, autoGainBtn, invertBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAtt, invertAtt;
    juce::ComboBox phaseBox, resBox;
    juce::Label latencyLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> phaseAtt, resAtt;
    juce::TextButton enlargeBtn, freezeBtn, analyzerSettingsBtn, presetBtn;
    juce::Rectangle<int> sizeBeforeEnlarge;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAtt, outAtt, scaleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> anaAtt, rangeAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;
    std::unique_ptr<DevSnapshot> devSnapshot;   // developer tool, inactive unless PRISMEQ_SNAPSHOT is set

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismEQEditor)
};
