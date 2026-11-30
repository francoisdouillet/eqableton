#include "PluginEditor.h"
#include "gui/Theme.h"

using namespace juce;
using namespace theme;

PrismEQEditor::PrismEQEditor (PrismEQProcessor& p)
    : AudioProcessorEditor (&p), proc (p), display (p), panel (p), meter (p)
{
    setLookAndFeel (&lnf);

    addAndMakeVisible (display);
    addAndMakeVisible (panel);
    addAndMakeVisible (meter);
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

    // "Agrandir": grow the window to (almost) the whole screen, click again to restore
    enlargeBtn.setButtonText ("Agrandir");
    enlargeBtn.setTooltip (u8 ("Agrandir la fenêtre à la taille de l'écran (cliquez à nouveau pour revenir)"));
    enlargeBtn.onClick = [this]
    {
        if (sizeBeforeEnlarge.isEmpty())
        {
            sizeBeforeEnlarge = getLocalBounds();
            const auto* d = Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
            const auto area = d != nullptr ? d->userArea : Rectangle<int> (0, 0, 1600, 900);
            setSize (jlimit (1000, 2400, area.getWidth() - 40), jlimit (560, 1500, area.getHeight() - 90));
            enlargeBtn.setButtonText (u8 ("Réduire"));
        }
        else
        {
            setSize (sizeBeforeEnlarge.getWidth(), sizeBeforeEnlarge.getHeight());
            sizeBeforeEnlarge = {};
            enlargeBtn.setButtonText ("Agrandir");
        }
    };
    addAndMakeVisible (enlargeBtn);

    freezeBtn.setButtonText ("Geler");
    freezeBtn.setTooltip (u8 ("Figer le spectre pour l'examiner (l'audio n'est pas affecté)"));
    freezeBtn.setColour (TextButton::buttonOnColourId, Colour (0xff3d7ea6));
    freezeBtn.onClick = [this] { display.setFrozen (! display.isFrozen()); freezeBtn.setToggleState (display.isFrozen(), dontSendNotification); };
    addAndMakeVisible (freezeBtn);

    analyzerSettingsBtn.setButtonText (u8 ("Réglages"));
    analyzerSettingsBtn.setTooltip (u8 ("Résolution, vitesse, lissage, inclinaison, échelle et plancher de l'analyseur"));
    analyzerSettingsBtn.onClick = [this] { display.showAnalyzerMenu(); };
    addAndMakeVisible (analyzerSettingsBtn);

    inAtt    = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "input", inSlider);
    outAtt   = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "output", outSlider);
    scaleAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "scale", scaleSlider);
    anaAtt   = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "analyzer", analyzerBox);
    rangeAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "range", rangeBox);

    setResizable (true, true);
    setResizeLimits (1000, 560, 2400, 1500);
    setSize (1240, 700);
    devSnapshot = std::make_unique<DevSnapshot> (*this, p, [this] { display.selectOnly (2); });
    startTimerHz (10);
}

PrismEQEditor::~PrismEQEditor()
{
    proc.soloBand.store (-1);   // never leave the plugin soloed with its window closed
    setLookAndFeel (nullptr);
}

void PrismEQEditor::timerCallback()
{
    panel.refreshEnablement();
    panel.setSelectionCount (display.numSelected());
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
    if (getWidth() >= 1150)   // subtitle only when there is room next to the top-bar controls
    {
        g.setColour (kText.withAlpha (0.6f));
        g.setFont (Font (FontOptions (12.0f)));
        g.drawText (u8 ("24 bandes  •  dynamique  •  M/S"), top.withTrimmedLeft (100), Justification::centredLeft);
    }
}

void PrismEQEditor::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (42).reduced (14, 8);
    rangeBox.setBounds (top.removeFromRight (96));
    rangeLabel.setBounds (top.removeFromRight (56));
    top.removeFromRight (8);
    analyzerSettingsBtn.setBounds (top.removeFromRight (74));
    top.removeFromRight (4);
    freezeBtn.setBounds (top.removeFromRight (58));
    top.removeFromRight (4);
    analyzerBox.setBounds (top.removeFromRight (112));
    analyzerLabel.setBounds (top.removeFromRight (70));
    top.removeFromRight (12);
    bypassBtn.setBounds (top.removeFromRight (80));
    top.removeFromRight (6);
    enlargeBtn.setBounds (top.removeFromRight (80));

    auto bottom = r.removeFromBottom (150).reduced (10, 8);
    auto globals = bottom.removeFromRight (240);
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
        // (re)create the value box now that the look-and-feel is in place, sized to the column
        s->setTextBoxStyle (Slider::TextBoxBelow, false, kw - 4, 18);
    }

    r = r.reduced (10, 0);
    meter.setBounds (r.removeFromRight (40).withTrimmedBottom (18));
    r.removeFromRight (4);
    display.setBounds (r);
}
