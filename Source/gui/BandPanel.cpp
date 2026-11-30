#include "BandPanel.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

BandPanel::BandPanel (PrismEQProcessor& p) : proc (p)
{
    title.setFont (Font (FontOptions (15.0f, Font::bold)));
    addAndMakeVisible (title);

    onBtn.setButtonText ("On");
    addAndMakeVisible (onBtn);
    delBtn.setButtonText ("Supprimer");
    delBtn.onClick = [this] { if (onDelete) onDelete(); };
    addAndMakeVisible (delBtn);

    // Solo = listen to this band's region only (GUI state, not saved)
    soloBtn.setButtonText ("Solo");
    soloBtn.setClickingTogglesState (false);
    soloBtn.setColour (TextButton::buttonOnColourId, Colour (0xffe0b341));
    soloBtn.setColour (TextButton::textColourOnId, Colour (0xff111318));
    soloBtn.setTooltip (u8 ("Écouter uniquement la zone de fréquences de cette bande"));
    soloBtn.onClick = [this]
    {
        if (band < 0) return;
        proc.soloBand.store (proc.soloBand.load() == band ? -1 : band);
        refreshEnablement();
    };
    addAndMakeVisible (soloBtn);

    typeBox.addItemList (PrismEQProcessor::typeNames(), 1);
    slopeBox.addItemList (PrismEQProcessor::slopeNames(), 1);
    stereoBox.addItemList (PrismEQProcessor::stereoNames(), 1);
    for (auto* c : { &typeBox, &slopeBox, &stereoBox }) addAndMakeVisible (*c);

    auto setupKnob = [this] (Slider& s, Label& l, const String& name, double def)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
        s.setDoubleClickReturnValue (true, def);
        addAndMakeVisible (s);
        l.setText (name, dontSendNotification);
        l.setJustificationType (Justification::centred);
        l.setFont (Font (FontOptions (12.0f)));
        addAndMakeVisible (l);
    };
    setupKnob (freq, lFreq, u8 ("Fréquence"), 1000.0);
    setupKnob (gain, lGain, "Gain", 0.0);
    setupKnob (q, lQ, "Q", 1.0);
    setupKnob (dyn, lDyn, "Dynamique", 0.0);
    setupKnob (thr, lThr, "Seuil", -30.0);

    setBand (-1);
}

void BandPanel::setBand (int b)
{
    onAtt.reset(); typeAtt.reset(); slopeAtt.reset(); stereoAtt.reset();
    freqAtt.reset(); gainAtt.reset(); qAtt.reset(); dynAtt.reset(); thrAtt.reset();
    band = b;

    const bool has = b >= 0;
    for (Component* c : std::initializer_list<Component*> { &onBtn, &soloBtn, &delBtn, &typeBox, &slopeBox, &stereoBox, &freq, &gain, &q, &dyn, &thr })
        c->setEnabled (has);

    if (! has)
    {
        title.setText (u8 ("Aucune bande sélectionnée"), dontSendNotification);
        soloBtn.setToggleState (false, dontSendNotification);
        resized();
        repaint();
        return;
    }

    setSelectionCount (selCount);
    auto& s = proc.apvts;
    onAtt     = std::make_unique<BA> (s, PrismEQProcessor::pid (b, "on"), onBtn);
    typeAtt   = std::make_unique<CA> (s, PrismEQProcessor::pid (b, "type"), typeBox);
    slopeAtt  = std::make_unique<CA> (s, PrismEQProcessor::pid (b, "slope"), slopeBox);
    stereoAtt = std::make_unique<CA> (s, PrismEQProcessor::pid (b, "stereo"), stereoBox);
    freqAtt   = std::make_unique<SA> (s, PrismEQProcessor::pid (b, "freq"), freq);
    gainAtt   = std::make_unique<SA> (s, PrismEQProcessor::pid (b, "gain"), gain);
    qAtt      = std::make_unique<SA> (s, PrismEQProcessor::pid (b, "q"), q);
    dynAtt    = std::make_unique<SA> (s, PrismEQProcessor::pid (b, "dyn"), dyn);
    thrAtt    = std::make_unique<SA> (s, PrismEQProcessor::pid (b, "thr"), thr);

    const Colour c = bandColour (b);
    for (auto* k : { &freq, &gain, &q, &dyn, &thr })
        k->setColour (Slider::rotarySliderFillColourId, c);

    refreshEnablement();
    repaint();
}

void BandPanel::refreshEnablement()
{
    if (band < 0) return;
    const auto& p = proc.bp[(size_t) band];
    const int t = (int) p.type->load();
    const bool g = eq::hasGain (t);
    gain.setEnabled (g);
    dyn.setEnabled (g);
    thr.setEnabled (g && std::abs (p.dyn->load()) > 0.05f);
    slopeBox.setEnabled (eq::isCut (t));
    soloBtn.setEnabled (eq::BandSolo::soloable (t));
    soloBtn.setToggleState (proc.soloBand.load() == band, dontSendNotification);
}

void BandPanel::setSelectionCount (int n)
{
    selCount = n;
    if (band < 0) return;
    String s = "Bande " + String (band + 1);
    if (n > 1) s << u8 ("  (+") << (n - 1) << u8 (" sélectionnée") << (n > 2 ? "s" : "") << ")";
    if (title.getText() != s) title.setText (s, dontSendNotification);
}

void BandPanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (kPanel);
    g.fillRoundedRectangle (r, 6.0f);
    if (band >= 0)
    {
        g.setColour (bandColour (band));
        g.fillRoundedRectangle (r.withWidth (5.0f), 2.5f);
    }
    else
    {
        g.setColour (kText.withAlpha (0.5f));
        g.setFont (Font (FontOptions (13.0f)));
        g.drawText (u8 ("Double-cliquez sur la courbe pour créer une bande, puis cliquez sur son point pour la régler ici."),
                    r.withTrimmedLeft (230.0f).reduced (10.0f, 0.0f), Justification::centredLeft);
    }
}

void BandPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto left = r.removeFromLeft (210);
    title.setBounds (left.removeFromTop (22));
    left.removeFromTop (6);
    auto row = left.removeFromTop (24);
    onBtn.setBounds (row.removeFromLeft (52));
    soloBtn.setBounds (row.removeFromLeft (56));
    delBtn.setBounds (row.withTrimmedLeft (6));
    left.removeFromTop (6);
    typeBox.setBounds (left.removeFromTop (24));
    left.removeFromTop (6);
    row = left.removeFromTop (24);
    slopeBox.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
    stereoBox.setBounds (row.withTrimmedLeft (6));

    r.removeFromLeft (16);
    const bool showKnobs = band >= 0;
    const int kw = 92;
    const std::array<std::pair<Slider*, Label*>, 5> knobs { { { &freq, &lFreq }, { &gain, &lGain }, { &q, &lQ }, { &dyn, &lDyn }, { &thr, &lThr } } };
    for (auto [s, l] : knobs)
    {
        auto col = r.removeFromLeft (kw);
        l->setBounds (col.removeFromTop (16));
        s->setBounds (col);
        s->setVisible (showKnobs);
        l->setVisible (showKnobs);
    }
}

