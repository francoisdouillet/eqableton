#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "PluginProcessor.h"
#include "gui/PrismLookAndFeel.h"
#include "gui/EQDisplay.h"
#include "gui/BandPanel.h"
#include "gui/LevelMeter.h"
#include "gui/HelpPanel.h"
#include "gui/DevSnapshot.h"
#include "gui/IconButton.h"

class PrismEQEditor : public juce::AudioProcessorEditor, private juce::Timer, private InstanceHub::Listener
{
public:
    // host != nullptr: this interface is shown inside the window of another instance (remote control)
    explicit PrismEQEditor (PrismEQProcessor&, PrismEQEditor* host = nullptr);

    // Show the full interface of another instance inside this window / come back to this one
    void openRemote (int instanceId);
    void closeRemote();
    PrismEQEditor* getRemote() const { return remote.get(); }
    PrismEQProcessor& getProcessor() const { return proc; }
    ~PrismEQEditor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void instanceRemoved (PrismEQProcessor&) override;
    void instanceClaimed (PrismEQProcessor&, void* newOwner) override;

    // Banner above the interface of another instance
    struct RemoteBar : juce::Component
    {
        RemoteBar();
        void paint (juce::Graphics&) override;
        void resized() override;
        juce::String text;
        juce::TextButton backBtn;
    } remoteBar;
    static constexpr int kRemoteBarHeight = 30;
    PrismEQEditor* const hostEditor;
    std::unique_ptr<PrismEQEditor> remote;
    void showPresetMenu();
    void askPresetName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> onOk);
    void saveUserPreset (const juce::String& name);
    void refreshPresetButton();
    void layoutLeftTools();
    bool keyPressed (const juce::KeyPress&) override;

    // Interface scale: every control lives in `content`, laid out at 100 % and scaled as a whole.
    struct ScaledContent : juce::Component
    {
        std::function<void (juce::Graphics&)> onPaint;
        std::function<void()> onLayout;
        void paint (juce::Graphics& g) override { if (onPaint) onPaint (g); }
        void resized() override { if (onLayout) onLayout(); }
    } content;
    int uiScalePercent() const;           // saved with the project (state property "uiScale")
    void setUiScale (int percent);
    void toggleFullSize();
    void paintContent (juce::Graphics&);
    void layoutContent();

    PresetManager presets;
    juce::Rectangle<int> leftToolsArea, globalsArea;
    IconButton undoBtn { IconButton::Icon::Undo }, redoBtn { IconButton::Icon::Redo };
    juce::TextButton abBtn, copyAbBtn;

    PrismEQProcessor& proc;
    PrismLookAndFeel lnf;
    EQDisplay display;
    BandPanel panel;
    LevelMeter meter;
    HelpPanel helpPanel;
    juce::TextButton helpBtn;
    void toggleHelp();
    juce::TooltipWindow tooltips { this, 700 };
    juce::ComboBox analyzerBox, rangeBox;
    juce::Label analyzerLabel, rangeLabel;
    juce::Slider inSlider, outSlider, scaleSlider;
    juce::Label inLabel, outLabel, scaleLabel;
    juce::ToggleButton bypassBtn, autoGainBtn, invertBtn;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAtt, invertAtt;
    juce::ComboBox phaseBox, resBox, charBox;
    juce::Label latencyLabel;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> phaseAtt, resAtt, charAtt;
    juce::TextButton enlargeBtn, freezeBtn, analyzerSettingsBtn, presetBtn;
    juce::Rectangle<int> sizeBeforeEnlarge;

    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inAtt, outAtt, scaleAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> anaAtt, rangeAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;
    std::unique_ptr<DevSnapshot> devSnapshot;   // developer tool, inactive unless PRISMEQ_SNAPSHOT is set

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PrismEQEditor)
};
