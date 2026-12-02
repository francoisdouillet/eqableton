#include "PluginEditor.h"
#include "gui/Theme.h"

using namespace juce;
using namespace theme;

PrismEQEditor::PrismEQEditor (PrismEQProcessor& p, PrismEQEditor* host)
    : AudioProcessorEditor (&p), hostEditor (host), proc (p), display (p), panel (p), meter (p)
{
    // the spectrum queues of an instance have one reader: if another window was showing it, it lets go
    proc.hub->claim (proc, host);
    proc.hub->listeners.add (this);

    setLookAndFeel (&lnf);
    // everything lives in `content`, laid out at 100 % and scaled as a whole (interface size)
    addAndMakeVisible (content);
    content.onPaint = [this] (Graphics& g) { paintContent (g); };
    content.onLayout = [this] { layoutContent(); };

    content.addAndMakeVisible (display);
    content.addAndMakeVisible (panel);
    content.addAndMakeVisible (meter);
    display.onSelectionChanged = [this] (int b) { panel.setBand (b); panel.resized(); panel.repaint(); };
    display.onOpenInstance = [this] (int id)
    {
        // asynchronous: the interface that was clicked may be the one to close
        Component::SafePointer<PrismEQEditor> target (hostEditor != nullptr ? hostEditor : this);
        MessageManager::callAsync ([target, id] { if (target != nullptr) target->openRemote (id); });
    };
    addChildComponent (remoteBar);
    remoteBar.backBtn.onClick = [this] { closeRemote(); };

    helpBtn.setButtonText ("?");
    helpBtn.setTooltip (u8 ("Mode d'emploi (F1)"));
    helpBtn.onClick = [this] { toggleHelp(); };
    content.addAndMakeVisible (helpBtn);
    helpPanel.onClose = [this] { toggleHelp(); };
    content.addChildComponent (helpPanel);

    panel.onDelete = [this] { display.deleteBand (display.getSelected()); };

    analyzerBox.addItemList ({ "Off", "Pre", "Post", "Pre + Post" }, 1);
    rangeBox.addItemList ({ u8 ("± 3 dB"), u8 ("± 6 dB"), u8 ("± 12 dB"), u8 ("± 30 dB") }, 1);
    content.addAndMakeVisible (analyzerBox);
    content.addAndMakeVisible (rangeBox);
    analyzerLabel.setText ("Analyseur", dontSendNotification);
    rangeLabel.setText (u8 ("Échelle"), dontSendNotification);
    for (auto* l : { &analyzerLabel, &rangeLabel }) { l->setJustificationType (Justification::centredRight); content.addAndMakeVisible (*l); }

    for (auto* s : { &inSlider, &outSlider, &scaleSlider })
    {
        s->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
        s->setRepaintsOnMouseActivity (true);
        content.addAndMakeVisible (*s);
    }
    inSlider.setDoubleClickReturnValue (true, 0.0);
    outSlider.setDoubleClickReturnValue (true, 0.0);
    scaleSlider.setDoubleClickReturnValue (true, 100.0);
    inLabel.setText (u8 ("Entrée"), dontSendNotification);
    outLabel.setText ("Sortie", dontSendNotification);
    scaleLabel.setText (u8 ("Échelle gain"), dontSendNotification);
    for (auto* l : { &inLabel, &outLabel, &scaleLabel }) { l->setJustificationType (Justification::centred); l->setFont (Font (FontOptions (12.0f))); content.addAndMakeVisible (*l); }

    bypassBtn.setButtonText ("Bypass");
    bypassBtn.setColour (ToggleButton::tickColourId, Colour (0xffff7a59));
    content.addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "bypass", bypassBtn);

    // "Taille": full-screen size toggle and interface scale (75 - 150 %)
    enlargeBtn.setButtonText ("Taille");
    enlargeBtn.setTooltip (u8 ("Agrandir la fenêtre à la taille de l'écran, ou changer l'échelle de l'interface"));
    enlargeBtn.onClick = [this]
    {
        PopupMenu m;
        m.addItem (1, sizeBeforeEnlarge.isEmpty() ? u8 ("Agrandir à la taille de l'écran") : u8 ("Revenir à la taille précédente"));
        m.addSeparator();
        m.addSectionHeader (u8 ("Échelle de l'interface"));
        const int current = uiScalePercent();
        for (int pct : { 75, 90, 100, 110, 125, 150 })
            m.addItem (100 + pct, String (pct) + " %", true, pct == current);
        Component::SafePointer<PrismEQEditor> safe (this);
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&enlargeBtn), [safe] (int r)
        {
            if (safe == nullptr || r <= 0) return;
            if (r == 1) safe->toggleFullSize();
            else safe->setUiScale (r - 100);
        });
    };
    content.addAndMakeVisible (enlargeBtn);

    freezeBtn.setButtonText ("Geler");
    freezeBtn.setTooltip (u8 ("Figer le spectre pour l'examiner (l'audio n'est pas affecté)"));
    freezeBtn.onClick = [this] { display.setFrozen (! display.isFrozen()); freezeBtn.setToggleState (display.isFrozen(), dontSendNotification); };
    content.addAndMakeVisible (freezeBtn);

    analyzerSettingsBtn.setButtonText (u8 ("Réglages"));
    analyzerSettingsBtn.setTooltip (u8 ("Résolution, vitesse, lissage, inclinaison, échelle et plancher de l'analyseur"));
    analyzerSettingsBtn.onClick = [this] { display.showAnalyzerMenu(); };
    content.addAndMakeVisible (analyzerSettingsBtn);

    inAtt    = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "input", inSlider);
    outAtt   = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "output", outSlider);
    scaleAtt = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (p.apvts, "scale", scaleSlider);
    anaAtt   = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "analyzer", analyzerBox);
    rangeAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "range", rangeBox);

    autoGainBtn.setButtonText ("Gain auto");
    autoGainBtn.setTooltip (u8 ("Compense automatiquement le changement de volume dû à l'égalisation, "
                                "pour comparer à volume égal"));
    invertBtn.setButtonText (u8 ("Ø"));
    invertBtn.setTooltip (u8 ("Inverser la polarité (phase) du signal de sortie"));
    for (auto* b : { &autoGainBtn, &invertBtn }) content.addAndMakeVisible (*b);
    autoGainAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "autogain", autoGainBtn);
    invertAtt   = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment> (p.apvts, "invert", invertBtn);

    // ---- phase mode ----
    phaseBox.addItemList (params::phaseModeNames(), 1);
    phaseBox.setTooltip (u8 ("Zéro latence : filtres classiques, aucun retard.\n"
                             "Naturelle : réponse d'un égaliseur analogique (amplitude et phase), sans retard, plus de CPU.\n"
                             "Linéaire : aucune rotation de phase ; ajoute un retard (compensé par Ableton). "
                             "Les parties dynamiques et les bandes passe-tout restent en filtres classiques."));
    resBox.addItemList (params::linearResNames(), 1);
    resBox.setTooltip (u8 ("Résolution de la phase linéaire : plus elle est haute, plus les graves sont précis, "
                           "mais plus le retard est long. Basse : ~43 ms, Moyenne : ~85 ms, Haute : ~170 ms (à 48 kHz)."));
    latencyLabel.setFont (Font (FontOptions (11.0f)));
    latencyLabel.setJustificationType (Justification::centredRight);
    for (Component* c : std::initializer_list<Component*> { &phaseBox, &resBox, &latencyLabel }) content.addAndMakeVisible (*c);
    phaseAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "phasemode", phaseBox);
    resAtt   = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "linres", resBox);

    // ---- character (coloration) ----
    for (int i = 0; i < params::characterNames().size(); ++i)   // same order as the parameter
        charBox.addItem (u8 ("Caractère : ") + params::characterNames()[i], i + 1);
    charBox.setTooltip (u8 ("Caractère : couleur analogique de la correction.\n"
                            "Propre : aucune coloration.\n"
                            "Doux : légères harmoniques impaires, discrètes.\n"
                            "Chaud : plus d'harmoniques, dont des paires (son plus rond et plus dense).\n"
                            "Seul ce que l'EQ ajoute ou retire est coloré : une bande à 0 dB reste propre. "
                            "La couleur augmente avec la correction et le niveau. Aucun retard ajouté."));
    content.addAndMakeVisible (charBox);
    charAtt = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (p.apvts, "character", charBox);

    // ---- workflow: presets, undo / redo, A/B ----
    presetBtn.setTooltip (u8 ("Presets d'usine et presets personnels : charger, enregistrer, renommer, supprimer"));
    presetBtn.onClick = [this] { showPresetMenu(); };
    content.addAndMakeVisible (presetBtn);

    undoBtn.setTooltip (u8 ("Annuler (Ctrl+Z)"));
    redoBtn.setTooltip (u8 ("Rétablir (Ctrl+Y)"));
    undoBtn.onClick = [this] { proc.undo(); };
    redoBtn.onClick = [this] { proc.redo(); };
    abBtn.setTooltip (u8 ("Comparer deux réglages : cliquez pour passer de A à B"));
    abBtn.onClick = [this] { proc.toggleAB(); };
    copyAbBtn.setTooltip (u8 ("Copier le réglage actuel dans l'autre emplacement"));
    copyAbBtn.onClick = [this] { proc.copyToOtherSlot(); };
    for (Component* b : std::initializer_list<Component*> { &undoBtn, &redoBtn, &abBtn, &copyAbBtn }) content.addAndMakeVisible (*b);

    analyzerBox.setTooltip (u8 ("Analyseur de spectre : avant l'EQ (Pre), après (Post) ou les deux"));
    rangeBox.setTooltip (u8 ("Échelle verticale de la courbe d'EQ"));
    analyzerLabel.setVisible (false);
    rangeLabel.setVisible (false);

    if (hostEditor != nullptr)      // sized and scaled by the window it is in
    {
        enlargeBtn.setVisible (false);
        startTimerHz (20);
        return;
    }

    setResizable (true, true);
    const float s = uiScalePercent() / 100.0f;
    setResizeLimits (roundToInt (1000 * s), roundToInt (560 * s), roundToInt (2400 * s), roundToInt (1500 * s));
    setSize (roundToInt (1240 * s), roundToInt (700 * s));
    devSnapshot = std::make_unique<DevSnapshot> (*this, p, [this]
    {
        display.selectOnly (2);
        // developer snapshot of EQ Sketch: a "drawn" curve and the bands created from it
        if (SystemStats::getEnvironmentVariable ("PRISMEQ_SNAPSHOT_SKETCH", {}).isNotEmpty())
        {
            std::vector<double> t ((size_t) eq::SketchGrid::size);
            for (int i = 0; i < eq::SketchGrid::size; ++i)
            {
                const double f = eq::SketchGrid::freqAt (i), a = std::log2 (f / 300.0), b = std::log2 (f / 3000.0);
                t[(size_t) i] = 5.0 * std::exp (-a * a / 0.18) - 4.0 * std::exp (-b * b / 0.12)
                              + eq::analogMagnitudeDb (eq::HighShelf, 9000, 3, 0.71, eq::kSlope12, f) + 0.6 * std::sin (i * 1.7);   // shaky hand
            }
            display.applySketch (t);
            display.showSketchOverlay (t);
        }
        // developer snapshot of EQ Match: panel open with a proposal
        if (SystemStats::getEnvironmentVariable ("PRISMEQ_SNAPSHOT_MATCH", {}).isNotEmpty())
        {
            std::vector<double> c ((size_t) eq::SketchGrid::size);
            for (int i = 0; i < eq::SketchGrid::size; ++i)
            {
                const double f = eq::SketchGrid::freqAt (i);
                c[(size_t) i] = eq::analogMagnitudeDb (eq::LowShelf, 120, 2.5, 0.71, eq::kSlope12, f) + eq::analogMagnitudeDb (eq::Bell, 2500, -3, 1.2, eq::kSlope12, f);
            }
            display.setMatchOpen (true);
            display.setMatchProposal (eq::fitSketch (c, 6));
        }
    });
    startTimerHz (20);
}

PrismEQEditor::~PrismEQEditor()
{
    remote.reset();
    proc.hub->listeners.remove (this);
    proc.soloBand.store (-1);   // never leave the plugin soloed with its window closed
    setLookAndFeel (nullptr);
}

//==============================================================================
// Remote control of another instance

PrismEQEditor::RemoteBar::RemoteBar()
{
    backBtn.setColour (TextButton::buttonColourId, kInk);
    backBtn.setColour (TextButton::textColourOffId, Colours::white);
    addAndMakeVisible (backBtn);
}

void PrismEQEditor::RemoteBar::paint (Graphics& g)
{
    g.fillAll (kAccent);
    g.setColour (kInk);
    g.setFont (Font (FontOptions (14.0f, Font::bold)));
    g.drawText (text, getLocalBounds().withTrimmedLeft (14).withTrimmedRight (backBtn.getWidth() + 20), Justification::centredLeft);
}

void PrismEQEditor::RemoteBar::resized() { backBtn.setBounds (getLocalBounds().removeFromRight (230).reduced (6, 4)); }

void PrismEQEditor::openRemote (int id)
{
    auto* target = proc.hub->find (id);
    if (target == &proc) { closeRemote(); return; }
    // its own window is open: two windows cannot read the same spectrum queues
    if (target == nullptr || target->getActiveEditor() != nullptr) return;

    remote.reset();
    remote = std::make_unique<PrismEQEditor> (*target, this);
    addAndMakeVisible (*remote);
    content.setVisible (false);
    tooltips.setMillisecondsBeforeTipAppears (std::numeric_limits<int>::max());   // the inner interface has its own
    remoteBar.text = u8 ("Vous réglez une autre piste : ") + target->getInstanceName();
    remoteBar.backBtn.setButtonText (u8 ("Revenir à ") + proc.getInstanceName());
    remoteBar.setVisible (true);
    resized();
}

void PrismEQEditor::closeRemote()
{
    if (remote == nullptr) return;
    remote.reset();
    remoteBar.setVisible (false);
    content.setVisible (true);
    tooltips.setMillisecondsBeforeTipAppears (700);
}

void PrismEQEditor::instanceRemoved (PrismEQProcessor& p)                 { if (remote != nullptr && &remote->proc == &p) closeRemote(); }
void PrismEQEditor::instanceClaimed (PrismEQProcessor& p, void* newOwner) { if (remote != nullptr && &remote->proc == &p && newOwner != this) closeRemote(); }

void PrismEQEditor::timerCallback()
{
    if (remote != nullptr)
    {
        const auto t = u8 ("Vous réglez une autre piste : ") + remote->proc.getInstanceName();
        if (t != remoteBar.text) { remoteBar.text = t; remoteBar.repaint(); }
    }
    panel.refreshEnablement();
    panel.setSelectionCount (display.numSelected());
    undoBtn.setEnabled (proc.canUndo());
    redoBtn.setEnabled (proc.canRedo());
    const String ab = proc.activeSlot() == 'A' ? "A" : "B";
    if (abBtn.getButtonText() != ab)
    {
        abBtn.setButtonText (ab);
        copyAbBtn.setButtonText (ab == "A" ? u8 ("A→B") : u8 ("B→A"));
    }
    refreshPresetButton();

    // phase mode: resolution only matters in linear mode; show the actual latency
    const bool linear = (int) proc.apvts.getRawParameterValue ("phasemode")->load() == 2;
    if (resBox.isVisible() != linear) { resBox.setVisible (linear); layoutContent(); }
    const int lat = proc.getActiveLatency();
    const String latText = lat > 0 ? u8 ("Latence ") + String (roundToInt (lat * 1000.0 / proc.currentSampleRate.load())) + " ms"
                                   : u8 ("Latence 0");
    if (latencyLabel.getText() != latText) latencyLabel.setText (latText, dontSendNotification);
}

void PrismEQEditor::toggleHelp()
{
    if (helpPanel.isVisible())
    {
        helpPanel.setVisible (false);
        if (isShowing()) display.grabKeyboardFocus();
    }
    else helpPanel.open();
}

bool PrismEQEditor::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::F1Key) { toggleHelp(); return true; }
    const auto mods = k.getModifiers();
    if (mods.isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z'))
    {
        if (mods.isShiftDown()) proc.redo(); else proc.undo();
        return true;
    }
    if (mods.isCommandDown() && (k.getKeyCode() == 'Y' || k.getKeyCode() == 'y'))
    {
        proc.redo();
        return true;
    }
    return false;
}

void PrismEQEditor::layoutLeftTools()
{
    auto t = leftToolsArea;
    undoBtn.setBounds (t.removeFromLeft (30));
    t.removeFromLeft (2);
    redoBtn.setBounds (t.removeFromLeft (30));
    t.removeFromLeft (8);
    abBtn.setBounds (t.removeFromLeft (30));
    t.removeFromLeft (2);
    copyAbBtn.setBounds (t.removeFromLeft (46));
}

void PrismEQEditor::refreshPresetButton()
{
    const auto name = proc.getPresetName();
    const String text = name.isEmpty() ? String ("Presets") : "Preset : " + name;
    if (presetBtn.getButtonText() != text) presetBtn.setButtonText (text);
}

void PrismEQEditor::askPresetName (const String& title, const String& initial, std::function<void (String)> onOk)
{
    auto* w = new AlertWindow (title, u8 ("Nom du preset :"), MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", initial);
    w->addButton ("OK", 1, KeyPress (KeyPress::returnKey));
    w->addButton ("Annuler", 0, KeyPress (KeyPress::escapeKey));
    Component::SafePointer<PrismEQEditor> safe (this);
    w->enterModalState (true, ModalCallbackFunction::create ([safe, w, onOk] (int result)
    {
        const auto name = PresetManager::sanitise (w->getTextEditorContents ("name"));
        if (safe != nullptr && result == 1 && name.isNotEmpty()) onOk (name);
    }), true);
}

void PrismEQEditor::saveUserPreset (const String& name)
{
    auto doSave = [this, name]
    {
        proc.setPresetName (name);
        if (auto xml = proc.stateToXml())
            if (! presets.save (name, *xml))
                AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "PrismEQ",
                                                  u8 ("Impossible d'enregistrer le preset dans\n") + presets.folder().getFullPathName());
    };
    if (! presets.exists (name)) { doSave(); return; }

    Component::SafePointer<PrismEQEditor> safe (this);
    AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "PrismEQ",
                                  u8 ("Le preset « ") + name + u8 (" » existe déjà. Le remplacer ?"),
                                  "Remplacer", "Annuler", this,
                                  ModalCallbackFunction::create ([safe, doSave] (int r) { if (safe != nullptr && r == 1) doSave(); }));
}

void PrismEQEditor::showPresetMenu()
{
    PopupMenu m;
    const auto& factoryList = factory::presets();
    m.addSectionHeader (u8 ("Presets d'usine"));
    for (int i = 0; i < (int) factoryList.size(); ++i)
        m.addItem (1000 + i, String::fromUTF8 (factoryList[(size_t) i].name));

    const auto userList = presets.list();
    const auto current = proc.getPresetName();
    m.addSectionHeader ("Mes presets");
    if (userList.isEmpty()) m.addItem (-1, u8 ("(aucun pour l'instant)"), false);
    for (int i = 0; i < userList.size(); ++i)
        m.addItem (2000 + i, userList[i], true, userList[i] == current);

    const bool isUser = current.isNotEmpty() && presets.exists (current);
    m.addSeparator();
    m.addItem (1, u8 ("Enregistrer sous…"));
    m.addItem (2, u8 ("Renommer « ") + current + u8 (" »…"), isUser);
    m.addItem (3, u8 ("Supprimer « ") + current + u8 (" »…"), isUser);
    m.addItem (4, u8 ("Ouvrir le dossier des presets"));

    Component::SafePointer<PrismEQEditor> safe (this);
    m.showMenuAsync (PopupMenu::Options().withTargetComponent (&presetBtn), [safe, userList, current] (int r)
    {
        if (safe == nullptr || r <= 0) return;
        auto& ed = *safe;
        if (r >= 2000)
        {
            const auto name = userList[r - 2000];
            if (auto xml = ed.presets.load (name)) { ed.proc.loadStateXml (*xml); ed.proc.setPresetName (name); }
        }
        else if (r >= 1000) ed.proc.applyFactoryPreset (r - 1000);
        else if (r == 1) ed.askPresetName (u8 ("Enregistrer le preset"), current, [safe] (String n) { if (safe != nullptr) safe->saveUserPreset (n); });
        else if (r == 2) ed.askPresetName (u8 ("Renommer le preset"), current, [safe, current] (String n)
        {
            if (safe == nullptr) return;
            if (safe->presets.rename (current, n)) safe->proc.setPresetName (n);
            else AlertWindow::showMessageBoxAsync (MessageBoxIconType::WarningIcon, "PrismEQ", u8 ("Impossible de renommer (le nom existe peut-être déjà)."));
        });
        else if (r == 3)
            AlertWindow::showOkCancelBox (MessageBoxIconType::QuestionIcon, "PrismEQ",
                                          u8 ("Supprimer le preset « ") + current + u8 (" » ?\nIl sera placé dans la corbeille."),
                                          "Supprimer", "Annuler", &ed,
                                          ModalCallbackFunction::create ([safe, current] (int res)
                                          {
                                              if (safe != nullptr && res == 1 && safe->presets.remove (current)) safe->proc.setPresetName ({});
                                          }));
        else if (r == 4)
        {
            ed.presets.folder().createDirectory();
            ed.presets.folder().startAsProcess();
        }
    });
}

int PrismEQEditor::uiScalePercent() const
{
    if (hostEditor != nullptr) return hostEditor->uiScalePercent();
    return jlimit (75, 150, (int) proc.apvts.state.getProperty ("uiScale", 100));
}

void PrismEQEditor::setUiScale (int percent)
{
    const float oldS = uiScalePercent() / 100.0f;
    proc.apvts.state.setProperty ("uiScale", jlimit (75, 150, percent), nullptr);
    const float s = uiScalePercent() / 100.0f;
    const int logicalW = roundToInt (getWidth() / oldS), logicalH = roundToInt (getHeight() / oldS);
    setResizeLimits (roundToInt (1000 * s), roundToInt (560 * s), roundToInt (2400 * s), roundToInt (1500 * s));
    setSize (roundToInt (logicalW * s), roundToInt (logicalH * s));
    resized();
}

void PrismEQEditor::toggleFullSize()
{
    if (sizeBeforeEnlarge.isEmpty())
    {
        sizeBeforeEnlarge = getLocalBounds();
        const auto* d = Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds());
        const auto area = d != nullptr ? d->userArea : Rectangle<int> (0, 0, 1600, 900);
        const float s = uiScalePercent() / 100.0f;
        setSize (jlimit (roundToInt (1000 * s), roundToInt (2400 * s), area.getWidth() - 40),
                 jlimit (roundToInt (560 * s), roundToInt (1500 * s), area.getHeight() - 90));
    }
    else
    {
        setSize (sizeBeforeEnlarge.getWidth(), sizeBeforeEnlarge.getHeight());
        sizeBeforeEnlarge = {};
    }
}

void PrismEQEditor::paint (Graphics& g)
{
    g.fillAll (kBg);
}

void PrismEQEditor::resized()
{
    // lay the content out at its logical size, then scale it to the window
    const float s = uiScalePercent() / 100.0f;
    content.setTransform (AffineTransform::scale (s));
    content.setBounds (0, 0, roundToInt (getWidth() / s), roundToInt (getHeight() / s));
    if (remote != nullptr)
    {
        const int bar = roundToInt (kRemoteBarHeight * s);
        remoteBar.setTransform (AffineTransform::scale (s));
        remoteBar.setBounds (0, 0, roundToInt (getWidth() / s), kRemoteBarHeight);
        remote->setBounds (0, bar, getWidth(), getHeight() - bar);
    }
}

void PrismEQEditor::paintContent (Graphics& g)
{
    g.fillAll (kBg);
    // the globals on the right share the look of the band panel
    g.setColour (kPanel);
    g.fillRoundedRectangle (globalsArea.toFloat(), 10.0f);

    // logo: white light enters the prism, the colours of the sound leave it
    const Point<float> c (27.0f, 22.0f);
    g.setColour (Colours::white);
    g.drawLine (8.0f, 26.0f, c.x - 4.0f, 21.0f, 1.8f);
    for (int i = 0; i < 5; ++i)
    {
        g.setColour (freqColour (40.0 * std::pow (4.2, i)));
        g.drawLine (c.x + 4.0f, 20.5f + (float) i * 0.7f, 49.0f, 16.0f + (float) i * 3.6f, 2.2f);
    }
    Path tri;
    tri.addTriangle (c.x, 11.0f, c.x - 10.5f, 30.0f, c.x + 10.5f, 30.0f);
    g.setColour (kBg);
    g.fillPath (tri);
    g.setColour (Colours::white);
    g.strokePath (tri, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));

    g.setFont (Font (FontOptions (18.0f, Font::bold)));
    g.drawText ("PrismEQ", Rectangle<int> (56, 0, 84, 42), Justification::centredLeft);
}

void PrismEQEditor::layoutContent()
{
    auto r = content.getLocalBounds();
    auto top = r.removeFromTop (42).reduced (14, 8);

    // left: title, presets (+ undo / redo / A-B, step 8b)
    // (everything fits from the minimum width of 1000 px: the preset button takes what is left)
    top.removeFromLeft (126);
    presetBtn.setBounds (top.removeFromLeft (jlimit (86, 200, top.getWidth() - 758)));
    top.removeFromLeft (6);
    leftToolsArea = top;   // laid out by layoutLeftTools()
    layoutLeftTools();

    // right: display range, analyzer, bypass, enlarge
    helpPanel.setBounds (content.getLocalBounds());
    helpBtn.setBounds (top.removeFromRight (26));
    top.removeFromRight (4);
    rangeBox.setBounds (top.removeFromRight (70));
    top.removeFromRight (4);
    analyzerSettingsBtn.setBounds (top.removeFromRight (68));
    top.removeFromRight (4);
    freezeBtn.setBounds (top.removeFromRight (50));
    top.removeFromRight (4);
    analyzerBox.setBounds (top.removeFromRight (90));
    top.removeFromRight (8);
    bypassBtn.setBounds (top.removeFromRight (78));
    top.removeFromRight (4);
    enlargeBtn.setBounds (top.removeFromRight (50));
    top.removeFromRight (6);
    charBox.setBounds (top.removeFromRight (132));

    auto bottom = r.removeFromBottom (176).reduced (10, 8);
    auto globals = bottom.removeFromRight (240);
    bottom.removeFromRight (8);
    panel.setBounds (bottom);
    globalsArea = globals.reduced (0, 1);

    globals = globals.reduced (10, 8);
    auto phaseRow = globals.removeFromTop (22);
    if (resBox.isVisible())
    {
        phaseBox.setBounds (phaseRow.removeFromLeft (phaseRow.getWidth() / 2 - 2));
        resBox.setBounds (phaseRow.withTrimmedLeft (4));
    }
    else phaseBox.setBounds (phaseRow);
    globals.removeFromTop (4);
    auto toggles = globals.removeFromBottom (22);
    autoGainBtn.setBounds (toggles.removeFromLeft (96));
    invertBtn.setBounds (toggles.removeFromLeft (46));
    latencyLabel.setBounds (toggles);
    globals.removeFromBottom (2);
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
