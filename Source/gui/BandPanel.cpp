#include "BandPanel.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

namespace
{
// Pop-up editor of a band's detector ("side-chain") filter: Auto, or manual frequency / Q.
class DetectorFilterEditor : public Component
{
public:
    DetectorFilterEditor (PrismEQProcessor& p, int band)
    {
        autoBtn.setButtonText (u8 ("Auto (suit la bande)"));
        addAndMakeVisible (autoBtn);
        for (auto* s : { &freq, &q, &intensity })
        {
            s->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
            s->setTextBoxStyle (Slider::TextBoxBelow, false, 76, 18);
            s->setColour (Slider::rotarySliderFillColourId, Colour (0xffff9f43));
            addAndMakeVisible (*s);
        }
        intensity.setColour (Slider::rotarySliderFillColourId, Colour (0xffff6b8b));
        for (auto* l : { &lf, &lq, &li }) { l->setJustificationType (Justification::centred); addAndMakeVisible (*l); }
        lf.setText (u8 ("Fréquence"), dontSendNotification);
        lq.setText ("Largeur (Q)", dontSendNotification);
        li.setText (u8 ("Intensité spectrale"), dontSendNotification);
        intensity.setTooltip (u8 ("Mode Spectral : part du dépassement qui est corrigée (100 % = jusqu'à la plage)"));
        info.setText (u8 ("Le détecteur n'écoute que cette zone du signal (piste ou sidechain). "
                          "En mode Spectral, c'est aussi la zone traitée."), dontSendNotification);
        info.setFont (Font (FontOptions (11.0f)));
        addAndMakeVisible (info);

        autoAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, PrismEQProcessor::pid (band, "scauto"), autoBtn);
        freqAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, PrismEQProcessor::pid (band, "scfreq"), freq);
        qAtt    = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, PrismEQProcessor::pid (band, "scq"), q);
        intAtt  = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, PrismEQProcessor::pid (band, "specint"), intensity);
        autoBtn.onStateChange = [this] { freq.setEnabled (! autoBtn.getToggleState()); q.setEnabled (! autoBtn.getToggleState()); };
        autoBtn.onStateChange();
        setSize (360, 180);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8);
        autoBtn.setBounds (r.removeFromTop (24));
        info.setBounds (r.removeFromBottom (32));
        const int w = r.getWidth() / 3;
        auto c1 = r.removeFromLeft (w), c2 = r.removeFromLeft (w);
        lf.setBounds (c1.removeFromTop (16)); freq.setBounds (c1);
        lq.setBounds (c2.removeFromTop (16)); q.setBounds (c2);
        li.setBounds (r.removeFromTop (16));  intensity.setBounds (r);
    }

private:
    ToggleButton autoBtn;
    Slider freq, q, intensity;
    Label lf, lq, li, info;
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> autoAtt;
    std::unique_ptr<AudioProcessorValueTreeState::SliderAttachment> freqAtt, qAtt, intAtt;
};
} // namespace

void BandPanel::showDetectorFilter()
{
    if (band < 0) return;
    auto* top = getTopLevelComponent();
    auto content = std::make_unique<DetectorFilterEditor> (proc, band);
    content->setLookAndFeel (&getLookAndFeel());
    CallOutBox::launchAsynchronously (std::move (content), top->getLocalArea (&scFilterBtn, scFilterBtn.getLocalBounds()), top);
}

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
    soloBtn.setColour (TextButton::textColourOnId, kInk);
    soloBtn.setTooltip (u8 ("Écouter uniquement la zone de fréquences de cette bande"));
    soloBtn.onClick = [this]
    {
        if (band < 0) return;
        proc.soloBand.store (proc.soloBand.load() == band ? -1 : band);
        refreshEnablement();
    };
    addAndMakeVisible (soloBtn);

    shapes.onTypeChanged = [this] { setSelectionCount (selCount); slope.updateText(); };
    addAndMakeVisible (shapes);
    slope.setSliderStyle (Slider::LinearBar);
    slope.setRepaintsOnMouseActivity (true);
    slope.setDoubleClickReturnValue (true, 12.0);
    slope.setTooltip (u8 ("Pente : raideur du filtre, de 6 à 96 dB par octave. Sur une Cloche ou un Shelf, une pente "
                          "raide donne des bords plus nets. Tout à droite : Brickwall (coupe-bas et coupe-haut)."));
    addAndMakeVisible (slope);
    stereoBox.addItemList (PrismEQProcessor::stereoNames(), 1);
    detBox.addItemList (params::detectNames(), 1);
    srcBox.addItemList (params::sourceNames(), 1);
    detBox.setTooltip (u8 ("Crête : réagit aux pointes (transitoires). RMS : réagit à l'énergie moyenne (plus doux).\n"
                           "Spectral : seules les fréquences qui dépassent le seuil sont corrigées, les voisines restent "
                           "intactes (ajoute ~43 ms de latence, compensée par Ableton)."));
    srcBox.setTooltip (u8 ("Piste : la bande réagit au son de cette piste. Sidechain : elle réagit à une autre piste "
                           "(dans Ableton, choisissez-la dans la section Sidechain du plugin)."));
    for (auto* c : { &stereoBox, &detBox, &srcBox }) addAndMakeVisible (*c);

    srcBox.onChange = [this] { if (band >= 0) proc.chooseSource (band, srcBox.getSelectedId() == 2); };
    detBox.onChange = [this] { if (band >= 0) proc.chooseDetection (band, detBox.getSelectedId() - 1); };

    fitBtn.setButtonText ("Caler");
    fitBtn.setTooltip (u8 ("Régler le seuil tout seul, d'après le son des prochaines secondes"));
    fitBtn.onClick = [this] { proc.fitThreshold (band); refreshEnablement(); };
    addAndMakeVisible (fitBtn);

    scFilterBtn.setButtonText (u8 ("Filtre…"));
    scFilterBtn.setTooltip (u8 ("Choisir les fréquences que la bande écoute pour se déclencher. Auto : sa propre zone. Avec un sidechain, elle écoute presque tout le son"));
    scFilterBtn.onClick = [this] { showDetectorFilter(); };
    addAndMakeVisible (scFilterBtn);

    // Dynamic EQ switch
    dynOnBtn.setButtonText ("Dynamique");
    dynOnBtn.setTooltip (u8 ("Le gain de la bande varie selon le niveau : au-dessus du seuil, la correction "
                             "progresse jusqu'à la plage (négative = réduction, positive = augmentation)."));
    dynOnBtn.onClick = [this] { if (dynOnBtn.getToggleState()) proc.dynamicTurnedOn (band); };
    addAndMakeVisible (dynOnBtn);

    scWarning.setFont (Font (FontOptions (11.0f)));
    scWarning.setColour (Label::textColourId, Colour (0xffe0b341));
    scWarning.setJustificationType (Justification::centredLeft);
    addChildComponent (scWarning);

    auto setupKnob = [this] (Slider& s, Label& l, const String& name, double def)
    {
        s.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (Slider::TextBoxBelow, false, 74, 18);
        s.setDoubleClickReturnValue (true, def);
        s.setRepaintsOnMouseActivity (true);
        addAndMakeVisible (s);
        l.setText (name, dontSendNotification);
        l.setJustificationType (Justification::centred);
        l.setFont (Font (FontOptions (12.0f)));
        addAndMakeVisible (l);
    };
    setupKnob (freq, lFreq, u8 ("Fréquence"), 1000.0);
    setupKnob (gain, lGain, "Gain", 0.0);
    setupKnob (q, lQ, "Q", 1.0);
    setupKnob (dyn, lDyn, "Plage", 0.0);
    setupKnob (thr, lThr, "Seuil", -30.0);
    setupKnob (atk, lAtk, "Attaque", 5.0);
    setupKnob (rel, lRel, u8 ("Relâchement"), 80.0);

    freq.onValueChange = [this] { updateAccent(); };

    setBand (-1);
}

void BandPanel::updateAccent()
{
    if (band < 0) return;
    const Colour c = freqColour (proc.bp[(size_t) band].freq->load());
    if (c == accent) return;
    accent = c;
    for (auto* k : { &freq, &gain, &q, &dyn, &thr, &atk, &rel })
        k->setColour (Slider::rotarySliderFillColourId, c);
    slope.setColour (Slider::trackColourId, c);
    for (auto* b : { &onBtn, &dynOnBtn }) b->setColour (ToggleButton::tickColourId, c);
    title.setColour (Label::textColourId, c);
    shapes.setAccent (c);
    repaint();
}

void BandPanel::setBand (int b)
{
    onAtt.reset(); dynOnAtt.reset(); slopeAtt.reset(); stereoAtt.reset(); detAtt.reset(); srcAtt.reset();
    freqAtt.reset(); gainAtt.reset(); qAtt.reset(); dynAtt.reset(); thrAtt.reset(); atkAtt.reset(); relAtt.reset();
    band = b;
    shapes.attach (b >= 0 ? proc.apvts.getParameter (PrismEQProcessor::pid (b, "type")) : nullptr);

    const bool has = b >= 0;
    for (Component* c : std::initializer_list<Component*> { &onBtn, &soloBtn, &delBtn, &dynOnBtn, &scFilterBtn, &slope, &stereoBox,
                                                            &detBox, &srcBox, &freq, &gain, &q, &dyn, &thr, &atk, &rel })
        c->setEnabled (has);

    if (! has)
    {
        title.setText ({}, dontSendNotification);
        soloBtn.setToggleState (false, dontSendNotification);
        scWarning.setVisible (false);
        resized();
        repaint();
        return;
    }

    setSelectionCount (selCount);
    auto& s = proc.apvts;
    auto id = [b] (const char* n) { return PrismEQProcessor::pid (b, n); };
    onAtt     = std::make_unique<BA> (s, id ("on"), onBtn);
    dynOnAtt  = std::make_unique<BA> (s, id ("dynon"), dynOnBtn);
    slopeAtt  = std::make_unique<SA> (s, id ("slope"), slope);
    slope.textFromValueFunction = [this] (double v)      // what the current shape really uses
    {
        const int t = band >= 0 ? (int) proc.bp[(size_t) band].type->load() : 0;
        if (! eq::hasSlope (t)) return String (u8 ("Pente : –"));
        if (eq::isCut (t) && v > 108.0) return String ("Brickwall");
        const double d = eq::effectiveSlope (t, eq::Slope (v));
        return (std::abs (d - std::round (d)) < 0.05 ? String (roundToInt (d)) : String (d, 1)) + " dB/oct";
    };
    slope.updateText();
    stereoAtt = std::make_unique<CA> (s, id ("stereo"), stereoBox);
    detAtt    = std::make_unique<ParameterAttachment> (*s.getParameter (id ("det")), [this] (float v) { detBox.setSelectedId (roundToInt (v) + 1, dontSendNotification); });
    srcAtt    = std::make_unique<ParameterAttachment> (*s.getParameter (id ("src")), [this] (float v) { srcBox.setSelectedId (roundToInt (v) + 1, dontSendNotification); });
    detAtt->sendInitialUpdate();
    srcAtt->sendInitialUpdate();
    freqAtt   = std::make_unique<SA> (s, id ("freq"), freq);
    gainAtt   = std::make_unique<SA> (s, id ("gain"), gain);
    qAtt      = std::make_unique<SA> (s, id ("q"), q);
    dynAtt    = std::make_unique<SA> (s, id ("dyn"), dyn);
    thrAtt    = std::make_unique<SA> (s, id ("thr"), thr);
    atkAtt    = std::make_unique<SA> (s, id ("atk"), atk);
    relAtt    = std::make_unique<SA> (s, id ("rel"), rel);

    updateAccent();

    refreshEnablement();
    resized();
    repaint();
}

void BandPanel::refreshEnablement()
{
    if (band < 0) return;
    updateAccent();
    const auto& p = proc.bp[(size_t) band];
    const int t = (int) p.type->load();
    const bool g = eq::hasGain (t);
    const bool dynamic = g && p.dynOn->load() > 0.5f;
    gain.setEnabled (g);
    dynOnBtn.setEnabled (g);
    for (Component* c : std::initializer_list<Component*> { &dyn, &thr, &atk, &rel, &detBox, &srcBox, &scFilterBtn, &fitBtn })
        c->setEnabled (dynamic);
    slope.setEnabled (eq::hasSlope (t));
    soloBtn.setEnabled (eq::BandSolo::soloable (t));
    soloBtn.setToggleState (proc.soloBand.load() == band, dontSendNotification);

    // level read by the detector, around the threshold knob
    const float now = proc.detPeakDb[(size_t) band].exchange (-200.0f);
    shownLevel = dynamic ? jmax (now, shownLevel - 3.0f) : -200.0f;
    const double pos01 = jlimit (0.0, 1.0, (shownLevel + 80.0) / 80.0);
    if (std::abs ((double) thr.getProperties().getWithDefault ("level", -1.0) - pos01) > 0.002)
    {
        thr.getProperties().set ("level", pos01);
        thr.repaint();
    }

    // a dynamic band that does nothing says why (the graph shows the full sentence)
    using S = PrismEQProcessor::DynamicState;
    const char* text = "";
    switch (proc.dynamicState (band))
    {
        case S::noRange:         text = "Plage à 0 dB"; break;
        case S::noSidechain:     text = "Sidechain non branché"; break;
        case S::silentSidechain: text = "Sidechain muet"; break;
        case S::fitting:         text = "Calage du seuil…"; break;
        case S::belowThreshold:  text = "Sous le seuil"; break;
        case S::off: case S::ok: break;
    }
    if (scWarning.getText() != u8 (text)) scWarning.setText (u8 (text), dontSendNotification);
    scWarning.setVisible (*text != 0);
}

void BandPanel::setSelectionCount (int n)
{
    selCount = n;
    if (band < 0) return;
    String s = String (band + 1) + "  " + PrismEQProcessor::typeNames()[(int) proc.bp[(size_t) band].type->load()];
    if (n > 1) s << u8 ("  (+") << (n - 1) << ")";
    if (title.getText() != s) title.setText (s, dontSendNotification);
}

void BandPanel::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat().reduced (1.0f);
    g.setColour (kPanel);
    g.fillRoundedRectangle (r, 10.0f);
    if (band >= 0)
    {
        // the band's light falls on its panel
        {
            Graphics::ScopedSaveState clip (g);
            Path shape;
            shape.addRoundedRectangle (r, 10.0f);
            g.reduceClipRegion (shape);
            g.setGradientFill (ColourGradient (accent.withAlpha (0.16f), r.getX(), r.getY(), accent.withAlpha (0.0f), r.getX() + 300.0f, r.getY() + 60.0f, false));
            g.fillRect (r);
        }
        if (! dynArea.isEmpty())   // the dynamic section
        {
            g.setColour (Colours::white.withAlpha (0.045f));
            g.fillRoundedRectangle (dynArea.toFloat(), 8.0f);
        }
    }
    else
    {
        auto t = r.withSizeKeepingCentre (r.getWidth() - 40.0f, 50.0f);
        g.setColour (Colours::white.withAlpha (0.9f));
        g.setFont (Font (FontOptions (17.0f, Font::bold)));
        g.drawText (u8 ("Aucune bande sélectionnée"), t.removeFromTop (26.0f), Justification::centred);
        g.setColour (kText);
        g.setFont (Font (FontOptions (13.0f)));
        g.drawText (u8 ("Cliquez sur un point du graphique pour le régler ici."), t, Justification::centred);
    }
}

void BandPanel::resized()
{
    auto r = getLocalBounds().reduced (14, 10);
    auto left = r.removeFromLeft (190);
    title.setBounds (left.removeFromTop (20).translated (-4, 0));
    left.removeFromTop (4);
    auto row = left.removeFromTop (22);
    onBtn.setBounds (row.removeFromLeft (52));
    soloBtn.setBounds (row.removeFromLeft (54));
    delBtn.setBounds (row.withTrimmedLeft (4));
    left.removeFromTop (6);
    shapes.setBounds (left.removeFromTop (55));
    left.removeFromTop (6);
    row = left.removeFromTop (24);
    slope.setBounds (row.removeFromLeft (row.getWidth() / 2 - 2));
    stereoBox.setBounds (row.withTrimmedLeft (4));
    for (Component* c : std::initializer_list<Component*> { &title, &onBtn, &soloBtn, &delBtn, &shapes, &slope, &stereoBox })
        c->setVisible (band >= 0);

    r.removeFromLeft (10);
    const bool show = band >= 0;
    const int dynColW = 104;
    const int kw = jlimit (54, 92, (r.getWidth() - dynColW - 12) / 7);

    auto place = [&] (Slider& s, Label& l)
    {
        auto col = r.removeFromLeft (kw);
        l.setBounds (col.removeFromTop (16));
        s.setBounds (col);
        s.setVisible (show);
        l.setVisible (show);
        s.setTextBoxStyle (Slider::TextBoxBelow, false, kw - 4, 18);
    };
    place (freq, lFreq);
    place (gain, lGain);
    place (q, lQ);

    // dynamic section: switch + detection + source, then range / threshold / attack / release
    r.removeFromLeft (6);
    dynArea = r.withWidth (dynColW + kw * 4 + 6).expanded (0, 4);
    auto dcol = r.removeFromLeft (dynColW).reduced (4, 0);
    dynOnBtn.setBounds (dcol.removeFromTop (24));
    dcol.removeFromTop (6);
    detBox.setBounds (dcol.removeFromTop (22));
    dcol.removeFromTop (6);
    srcBox.setBounds (dcol.removeFromTop (22));
    dcol.removeFromTop (4);
    auto tools = dcol.removeFromTop (20);
    fitBtn.setBounds (tools.removeFromRight (tools.getWidth() / 2 - 2));
    scFilterBtn.setBounds (tools.withTrimmedRight (4));
    scWarning.setBounds (dcol.removeFromTop (16));
    for (Component* c : std::initializer_list<Component*> { &dynOnBtn, &detBox, &srcBox, &scFilterBtn, &fitBtn })
        c->setVisible (show);
    if (! show) { scWarning.setVisible (false); dynArea = {}; }

    place (dyn, lDyn);
    place (thr, lThr);
    place (atk, lAtk);
    place (rel, lRel);
}
