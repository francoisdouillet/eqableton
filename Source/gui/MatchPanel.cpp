#include "MatchPanel.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

MatchPanel::MatchPanel()
{
    title.setText ("EQ Match", dontSendNotification);
    title.setFont (Font (FontOptions (14.0f, Font::bold)));
    refLabel.setText (u8 ("Référence :"), dontSendNotification);
    srcLabel.setText ("Votre son :", dontSendNotification);
    amountLabel.setText (u8 ("Intensité"), dontSendNotification);
    bandsLabel.setText ("Bandes max", dontSendNotification);
    info.setText (u8 ("Rapproche l'équilibre des fréquences de la référence (pas le timbre ni la dynamique). "
                      "Appliquer remplace les bandes ; Ctrl+Z annule."), dontSendNotification);
    info.setFont (Font (FontOptions (11.0f)));
    info.setColour (Label::textColourId, kText.withAlpha (0.75f));
    for (auto* l : { &title, &refLabel, &srcLabel, &refStatus, &srcStatus, &amountLabel, &bandsLabel, &info }) addAndMakeVisible (*l);
    for (auto* l : { &refStatus, &srcStatus }) l->setFont (Font (FontOptions (11.5f)));

    refSourceBox.addItem (u8 ("Sidechain (une autre piste)"), 1);
    refSourceBox.addItem (u8 ("Cette piste (capturer)"), 2);
    refSourceBox.setSelectedId (1, dontSendNotification);
    refSourceBox.setTooltip (u8 ("Sidechain : routez la piste de référence vers l'entrée sidechain de PrismEQ.\n"
                                 "Cette piste : jouez d'abord la référence sur cette piste, puis votre son."));
    refSourceBox.onChange = [this] { if (onSourceChanged) onSourceChanged(); };
    addAndMakeVisible (refSourceBox);

    for (auto* b : { &learnRefBtn, &learnSrcBtn })
    {
        b->setButtonText (u8 ("● Écouter"));
        b->setClickingTogglesState (false);
        b->setColour (TextButton::buttonOnColourId, Colour (0xffd9534f));
        addAndMakeVisible (*b);
    }
    learnRefBtn.onClick = [this] { if (onLearnReference) onLearnReference (! learnRefBtn.getToggleState()); };
    learnSrcBtn.onClick = [this] { if (onLearnSource) onLearnSource (! learnSrcBtn.getToggleState()); };

    proposeBtn.setButtonText ("Proposer");
    applyBtn.setButtonText ("Appliquer");
    cancelBtn.setButtonText ("Annuler");
    closeBtn.setButtonText (u8 ("×"));
    proposeBtn.onClick = [this] { if (onPropose) onPropose(); };
    applyBtn.onClick   = [this] { if (onApply) onApply(); };
    cancelBtn.onClick  = [this] { if (onCancel) onCancel(); };
    closeBtn.onClick   = [this] { if (onClose) onClose(); };
    for (auto* b : { &proposeBtn, &applyBtn, &cancelBtn, &closeBtn }) addAndMakeVisible (*b);

    for (auto* s : { &amountSlider, &maxBandsSlider })
    {
        s->setSliderStyle (Slider::LinearHorizontal);
        s->setTextBoxStyle (Slider::TextBoxRight, false, 46, 18);
        s->setColour (Slider::thumbColourId, Colour (0xff7ed957));
        s->setColour (Slider::trackColourId, Colour (0xff7ed957).withAlpha (0.6f));
        addAndMakeVisible (*s);
    }
    amountSlider.setRange (0.0, 100.0, 1.0);
    amountSlider.setValue (70.0, dontSendNotification);
    amountSlider.setTextValueSuffix (" %");
    maxBandsSlider.setRange (1.0, 12.0, 1.0);
    maxBandsSlider.setValue (6.0, dontSendNotification);
    amountSlider.onValueChange = [this] { if (applyBtn.isEnabled() && onPropose) onPropose(); };    // live update of the proposal
    maxBandsSlider.onValueChange = [this] { if (applyBtn.isEnabled() && onPropose) onPropose(); };

    setStatus (u8 ("rien d'écouté"), u8 ("rien d'écouté"), false, false);
    setSize (380, 214);
}

void MatchPanel::setLearning (bool reference, bool source)
{
    learnRefBtn.setToggleState (reference, dontSendNotification);
    learnSrcBtn.setToggleState (source, dontSendNotification);
    learnRefBtn.setButtonText (reference ? u8 ("■ Arrêter") : u8 ("● Écouter"));
    learnSrcBtn.setButtonText (source ? u8 ("■ Arrêter") : u8 ("● Écouter"));
}

void MatchPanel::setStatus (const String& r, const String& s, bool canPropose, bool hasProposal)
{
    if (refStatus.getText() != r) refStatus.setText (r, dontSendNotification);
    if (srcStatus.getText() != s) srcStatus.setText (s, dontSendNotification);
    proposeBtn.setEnabled (canPropose);
    applyBtn.setEnabled (hasProposal);
    cancelBtn.setEnabled (hasProposal);
}

void MatchPanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (Colour (0xf0151820));
    g.fillRoundedRectangle (r, 6.0f);
    g.setColour (Colour (0xff7ed957).withAlpha (0.6f));
    g.drawRoundedRectangle (r, 6.0f, 1.0f);
}

void MatchPanel::resized()
{
    auto r = getLocalBounds().reduced (10, 8);
    auto top = r.removeFromTop (22);
    closeBtn.setBounds (top.removeFromRight (24));
    title.setBounds (top);
    r.removeFromTop (4);

    auto row = r.removeFromTop (22);
    refLabel.setBounds (row.removeFromLeft (76));
    learnRefBtn.setBounds (row.removeFromRight (86));
    row.removeFromRight (4);
    refSourceBox.setBounds (row);
    refStatus.setBounds (r.removeFromTop (16).withTrimmedLeft (76));
    r.removeFromTop (2);

    row = r.removeFromTop (22);
    srcLabel.setBounds (row.removeFromLeft (76));
    learnSrcBtn.setBounds (row.removeFromRight (86));
    srcStatus.setBounds (row.withTrimmedLeft (4));
    r.removeFromTop (6);

    row = r.removeFromTop (20);
    amountLabel.setBounds (row.removeFromLeft (76));
    amountSlider.setBounds (row);
    row = r.removeFromTop (20);
    bandsLabel.setBounds (row.removeFromLeft (76));
    maxBandsSlider.setBounds (row);
    r.removeFromTop (6);

    row = r.removeFromTop (24);
    const int w = (row.getWidth() - 8) / 3;
    proposeBtn.setBounds (row.removeFromLeft (w));
    row.removeFromLeft (4);
    applyBtn.setBounds (row.removeFromLeft (w));
    row.removeFromLeft (4);
    cancelBtn.setBounds (row);
    info.setBounds (r);
}
