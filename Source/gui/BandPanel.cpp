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
    detBox.addItemList (params::detectNames(), 1);
    srcBox.addItemList (params::sourceNames(), 1);
    detBox.setTooltip (u8 ("Crête : réagit aux pointes (transitoires). RMS : réagit à l'énergie moyenne (plus doux).\n"
                           "Spectral : seules les fréquences qui dépassent le seuil sont corrigées, les voisines restent "
                           "intactes (ajoute ~43 ms de latence, compensée par Ableton)."));
    srcBox.setTooltip (u8 ("Piste : la bande réagit au son de cette piste. Sidechain : elle réagit à une autre piste "
                           "(dans Ableton, choisissez-la dans la section Sidechain du plugin)."));
    for (auto* c : { &typeBox, &slopeBox, &stereoBox, &detBox, &srcBox }) addAndMakeVisible (*c);

    scFilterBtn.setButtonText (u8 ("Filtre détecteur…"));
    scFilterBtn.setTooltip (u8 ("Choisir la zone de fréquences que le détecteur écoute (Auto = la zone de la bande)"));
    scFilterBtn.onClick = [this] { showDetectorFilter(); };
    addAndMakeVisible (scFilterBtn);

    // Dynamic EQ switch
    dynOnBtn.setButtonText ("Dynamique");
    dynOnBtn.setTooltip (u8 ("Le gain de la bande varie selon le niveau : au-dessus du seuil, la correction "
                             "progresse jusqu'à la plage (négative = réduction, positive = augmentation)."));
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

    setBand (-1);
}

void BandPanel::setBand (int b)
{
    onAtt.reset(); dynOnAtt.reset(); typeAtt.reset(); slopeAtt.reset(); stereoAtt.reset(); detAtt.reset(); srcAtt.reset();
    freqAtt.reset(); gainAtt.reset(); qAtt.reset(); dynAtt.reset(); thrAtt.reset(); atkAtt.reset(); relAtt.reset();
    band = b;

    const bool has = b >= 0;
    for (Component* c : std::initializer_list<Component*> { &onBtn, &soloBtn, &delBtn, &dynOnBtn, &scFilterBtn, &typeBox, &slopeBox, &stereoBox,
                                                            &detBox, &srcBox, &freq, &gain, &q, &dyn, &thr, &atk, &rel })
        c->setEnabled (has);

    if (! has)
    {
        title.setText (u8 ("Aucune bande sélectionnée"), dontSendNotification);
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
    typeAtt   = std::make_unique<CA> (s, id ("type"), typeBox);
    slopeAtt  = std::make_unique<CA> (s, id ("slope"), slopeBox);
    stereoAtt = std::make_unique<CA> (s, id ("stereo"), stereoBox);
    detAtt    = std::make_unique<CA> (s, id ("det"), detBox);
    srcAtt    = std::make_unique<CA> (s, id ("src"), srcBox);
    freqAtt   = std::make_unique<SA> (s, id ("freq"), freq);
    gainAtt   = std::make_unique<SA> (s, id ("gain"), gain);
    qAtt      = std::make_unique<SA> (s, id ("q"), q);
    dynAtt    = std::make_unique<SA> (s, id ("dyn"), dyn);
    thrAtt    = std::make_unique<SA> (s, id ("thr"), thr);
    atkAtt    = std::make_unique<SA> (s, id ("atk"), atk);
    relAtt    = std::make_unique<SA> (s, id ("rel"), rel);

    const Colour c = bandColour (b);
    for (auto* k : { &freq, &gain, &q, &dyn, &thr, &atk, &rel })
        k->setColour (Slider::rotarySliderFillColourId, c);

    refreshEnablement();
    resized();
    repaint();
}

void BandPanel::refreshEnablement()
{
    if (band < 0) return;
    const auto& p = proc.bp[(size_t) band];
    const int t = (int) p.type->load();
    const bool g = eq::hasGain (t);
    const bool dynamic = g && p.dynOn->load() > 0.5f;
    gain.setEnabled (g);
    dynOnBtn.setEnabled (g);
    for (Component* c : std::initializer_list<Component*> { &dyn, &thr, &atk, &rel, &detBox, &srcBox, &scFilterBtn })
        c->setEnabled (dynamic);
    slopeBox.setEnabled (eq::isCut (t));
    soloBtn.setEnabled (eq::BandSolo::soloable (t));
    soloBtn.setToggleState (proc.soloBand.load() == band, dontSendNotification);

    // a band triggered by the sidechain while none is connected does nothing: say so
    const bool wantsSc = dynamic && p.src->load() > 0.5f;
    const bool showWarn = wantsSc && ! proc.sidechainConnected.load();
    if (showWarn != scWarning.isVisible())
    {
        scWarning.setText (u8 ("Aucun sidechain branché"), dontSendNotification);
        scWarning.setVisible (showWarn);
    }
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
        // frame around the dynamic section
        if (! dynArea.isEmpty())
        {
            g.setColour (Colours::white.withAlpha (0.06f));
            g.fillRoundedRectangle (dynArea.toFloat(), 5.0f);
        }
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
    auto left = r.removeFromLeft (190);
    title.setBounds (left.removeFromTop (22));
    left.removeFromTop (6);
    auto row = left.removeFromTop (24);
    onBtn.setBounds (row.removeFromLeft (48));
    soloBtn.setBounds (row.removeFromLeft (52));
    delBtn.setBounds (row.withTrimmedLeft (6));
    left.removeFromTop (6);
    typeBox.setBounds (left.removeFromTop (24));
    left.removeFromTop (6);
    row = left.removeFromTop (24);
    slopeBox.setBounds (row.removeFromLeft (row.getWidth() / 2 - 3));
    stereoBox.setBounds (row.withTrimmedLeft (6));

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
    scFilterBtn.setBounds (dcol.removeFromTop (20));
    scWarning.setBounds (dcol.removeFromTop (16));
    for (Component* c : std::initializer_list<Component*> { &dynOnBtn, &detBox, &srcBox, &scFilterBtn })
        c->setVisible (show);
    if (! show) { scWarning.setVisible (false); dynArea = {}; }

    place (dyn, lDyn);
    place (thr, lThr);
    place (atk, lAtk);
    place (rel, lRel);
}
