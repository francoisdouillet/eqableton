#include "PluginEditor.h"
#include "gui/Theme.h"

using namespace juce;
using namespace theme;

PrismEQEditor::PrismEQEditor (PrismEQProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p), panel (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (display);
    addAndMakeVisible (panel);
    display.onSelectionChanged = [this] (int b) { panel.setBand (b); panel.resized(); panel.repaint(); };
    panel.onDelete = [this] { display.deleteBand (display.getSelected()); };

    analyzerBox.addItemList ({ "Off", "Pre", "Post", "Pre + Post" }, 1);
    rangeBox.addItemList ({ u8 ("± 3 dB"), u8 ("± 6 dB"), u8 ("± 12 dB"), u8 ("± 30 dB") }, 1);
    addAndMakeVisible (analyzerBox);
    addAndMakeVisible (rangeBox);
    analyzerLabel.setText ("Analyseur", dontSendNotification);
    rangeLabel.setText (u8 ("Échelle"), dontSendNotification);
    for (auto* l : { &analyzerLabel, &rangeLabel }) { l->setJustificationType (Justification::centredRight); addAndMakeVisible (*l); }

    for (auto* s : { &inSlider, &outSlider, &scaleSlider })
    {
        s->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
        addAndMakeVisible (*s);
    }
    inSlider.setDoubleClickReturnValue (true, 0.0);
    outSlider.setDoubleClickReturnValue (true, 0.0);
    scaleSlider.setDoubleClickReturnValue (true, 100.0);
    inLabel.setText (u8 ("Entrée"), dontSendNotification);
    outLabel.setText ("Sortie", dontSendNotification);
    scaleLabel.setText (u8 ("Échelle gain"), dontSendNotification);
    for (auto* l : { &inLabel, &outLabel, &scaleLabel }) { l->setJustificationType (Justification::centred); l->setFont (Font (FontOptions (12.0f))); addAndMakeVisible (*l); }

    bypassBtn.setButtonText ("Bypass");
    bypassBtn.setColour (ToggleButton::tickColourId, Colour (0xffff7a59));
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "bypass", bypassBtn);

    inAtt    = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "input", inSlider);
    outAtt   = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "output", outSlider);
    scaleAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "scale", scaleSlider);
    anaAtt   = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "analyzer", analyzerBox);
    rangeAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "range", rangeBox);

    setResizable (true, true);
    setResizeLimits (820, 520, 2400, 1500);
    setSize (1080, 660);
    startTimerHz (10);
}

PrismEQEditor::~PrismEQEditor()
{
    setLookAndFeel (nullptr);
}

void PrismEQEditor::timerCallback()
{
    panel.refreshEnablement();
}

void PrismEQEditor::paint (Graphics& g)
{
    g.fillAll (kBg);
    auto top = getLocalBounds().removeFromTop (42).reduced (14, 0);
    g.setColour (kAccent);
    g.setFont (Font (FontOptions (21.0f, Font::bold)));
    g.drawText ("Prism", top, Justification::centredLeft);
    g.setColour (Colours::white);
    g.drawText ("EQ", top.withTrimmedLeft (58), Justification::centredLeft);
    g.setColour (kText.withAlpha (0.6f));
    g.setFont (Font (FontOptions (12.0f)));
    g.drawText (u8 ("24 bandes  •  dynamique  •  M/S"), top.withTrimmedLeft (100), Justification::centredLeft);
}

void PrismEQEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (42).reduced (14, 8);
    rangeBox.setBounds (top.removeFromRight (100));
    rangeLabel.setBounds (top.removeFromRight (70));
    top.removeFromRight (12);
    analyzerBox.setBounds (top.removeFromRight (120));
    analyzerLabel.setBounds (top.removeFromRight (80));
    top.removeFromRight (16);
    bypassBtn.setBounds (top.removeFromRight (90));

    auto bottom = r.removeFromBottom (150).reduced (10, 8);
    auto globals = bottom.removeFromRight (290);
    bottom.removeFromRight (8);
    panel.setBounds (bottom);

    globals = globals.reduced (6, 4);
    const int kw = globals.getWidth() / 3;
    for (auto [s, l] : { std::pair<Slider*, Label*> (&inSlider, &inLabel), std::pair<Slider*, Label*> (&scaleSlider, &scaleLabel),
                         std::pair<Slider*, Label*> (&outSlider, &outLabel) })
    {
        auto col = globals.removeFromLeft (kw);
        l->setBounds (col.removeFromTop (16));
        s->setBounds (col);
    }

    display.setBounds (r.reduced (10, 0));
}
