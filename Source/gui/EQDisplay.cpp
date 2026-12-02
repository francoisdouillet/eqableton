#include "EQDisplay.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

EQDisplay::EQDisplay (PrismEQProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    proc.analyzerActive.store (true);

    sketchBtn.setButtonText ("Dessiner");
    sketchBtn.setTooltip (u8 ("EQ Sketch : dessinez la courbe voulue, les bandes sont créées automatiquement "
                              "(remplace les bandes actuelles ; Ctrl+Z pour annuler)"));
    sketchBtn.setColour (TextButton::buttonOnColourId, Colour (0xffff9f43));
    sketchBtn.setColour (TextButton::textColourOnId, kInk);
    sketchBtn.onClick = [this] { setSketchMode (! sketchMode); };
    addAndMakeVisible (sketchBtn);

    // ---- EQ Match ----
    matchBtn.setButtonText ("Match");
    matchBtn.setTooltip (u8 ("EQ Match : rapprocher l'équilibre des fréquences de cette piste de celui d'une référence"));
    matchBtn.setColour (TextButton::buttonOnColourId, Colour (0xff7ed957));
    matchBtn.setColour (TextButton::textColourOnId, kInk);
    matchBtn.onClick = [this] { setMatchOpen (! matchPanel.isVisible()); };
    addAndMakeVisible (matchBtn);
    addChildComponent (matchPanel);

    // the analyzer queues have a single reader: EQ Match listens to the blocks they deliver
    pre.tap  = [this] (const float* d, int n)
    {
        if (learningSrc) matchSrc.push (d, n);
        if (learningRef && matchPanel.referenceSource() == 1) matchRef.push (d, n);
    };
    side.tap = [this] (const float* d, int n)
    {
        if (learningRef && matchPanel.referenceSource() == 0) matchRef.push (d, n);
    };
    matchPanel.onLearnReference = [this] (bool on)
    {
        if (on) { learningSrc = learningSrc && matchPanel.referenceSource() == 0; matchRef.reset(); }   // one capture at a time on this track
        else if (matchRef.frames() > 0)
        {
            savedReference = matchRef.gridDb (proc.currentSampleRate.load());
            StringArray s; for (auto v : savedReference) s.add (String (v, 2));
            proc.apvts.state.setProperty ("matchRef", s.joinIntoString (","), nullptr);   // kept with the project
        }
        learningRef = on;
        updateMatchStatus();
    };
    matchPanel.onLearnSource = [this] (bool on)
    {
        if (on) { matchSrc.reset(); if (matchPanel.referenceSource() == 1) learningRef = false; }
        learningSrc = on;
        updateMatchStatus();
    };
    matchPanel.onPropose = [this] { proposeMatch(); };
    matchPanel.onApply   = [this] { applyBands (matchProposal); matchProposal.clear(); updateMatchStatus(); };
    matchPanel.onCancel  = [this] { matchProposal.clear(); updateMatchStatus(); repaint(); };
    matchPanel.onClose   = [this] { setMatchOpen (false); };
    {
        StringArray s;
        s.addTokens (proc.apvts.state.getProperty ("matchRef", "").toString(), ",", "");
        if (s.size() == eq::SketchGrid::size)
            for (auto& v : s) savedReference.push_back (v.getDoubleValue());
    }

    initTracks();
    for (int b = 0; b < kNumBands; ++b) wasUsed[(size_t) b] = isUsed (b);
    startTimerHz (30);
}

void EQDisplay::setMatchOpen (bool open)
{
    matchPanel.setVisible (open);
    matchBtn.setToggleState (open, dontSendNotification);
    if (! open)
    {
        learningRef = learningSrc = false;
        matchProposal.clear();
    }
    updateMatchStatus();
    repaint();
}

void EQDisplay::updateMatchStatus()
{
    const double sr = proc.currentSampleRate.load();
    auto describe = [sr] (const eq::SpectrumAverager& a, bool learning, bool saved)
    {
        if (a.frames() > 0) return (learning ? u8 ("écoute… ") : String()) + String (roundToInt (a.seconds (sr))) + u8 (" s analysées");
        if (learning) return u8 ("écoute… (lancez la lecture)");
        return saved ? u8 ("référence enregistrée") : u8 ("rien d'écouté");
    };
    const bool refReady = matchRef.frames() > 0 || ! savedReference.empty();
    String refText = describe (matchRef, learningRef, ! savedReference.empty());
    if (learningRef && matchPanel.referenceSource() == 0 && ! proc.sidechainConnected.load()) refText = u8 ("aucun sidechain branché");
    matchPanel.setLearning (learningRef, learningSrc);
    matchPanel.setStatus (refText, describe (matchSrc, learningSrc, false),
                          refReady && matchSrc.frames() > 4, ! matchProposal.empty());
}

void EQDisplay::proposeMatch()
{
    const double sr = proc.currentSampleRate.load();
    const auto ref = matchRef.frames() > 0 ? matchRef.gridDb (sr) : savedReference;
    if (ref.empty() || matchSrc.frames() == 0) return;
    const auto correction = eq::matchCorrection (ref, matchSrc.gridDb (sr), matchPanel.amount());
    matchProposal = eq::fitSketch (correction, matchPanel.maxBands());
    updateMatchStatus();
    repaint();
}

void EQDisplay::drawMatchProposal (Graphics& g)
{
    if (matchProposal.empty()) return;
    auto a = plotArea();
    Path p;
    const int cols = jmax (2, (int) (a.getWidth() / 2.0f));
    for (int c = 0; c < cols; ++c)
    {
        const float x = a.getX() + a.getWidth() * (float) c / (float) (cols - 1);
        const float y = jlimit (a.getY(), a.getBottom(), gainToY (eq::sketchResponseDb (matchProposal, xToFreq (x))));
        c == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
    }
    Path dashed;
    const float pattern[] = { 6.0f, 4.0f };
    PathStrokeType (2.0f).createDashedStroke (dashed, p, pattern, 2);
    g.setColour (Colour (0xff7ed957));
    g.fillPath (dashed);
    g.setFont (Font (FontOptions (11.5f, Font::bold)));
    g.drawText (u8 ("Proposition EQ Match (") + String ((int) matchProposal.size()) + u8 (" bandes) : Appliquer ou Annuler"),
                Rectangle<float> (a.getCentreX() - 200.0f, a.getBottom() - 52.0f, 400.0f, 16.0f), Justification::centred);
}

//==============================================================================
// EQ Sketch

void EQDisplay::setSketchMode (bool on)
{
    sketchMode = on;
    sketching = false;
    sketchBtn.setToggleState (on, dontSendNotification);
    std::fill (sketchDrawn.begin(), sketchDrawn.end(), false);
    setMouseCursor (on ? MouseCursor::CrosshairCursor : MouseCursor::NormalCursor);
    repaint();
}

// Records the drawn gain (display dB) on every grid point between the previous and this mouse position.
void EQDisplay::sketchTo (Point<float> p)
{
    using G = eq::SketchGrid;
    const double i0 = G::indexOf (xToFreq (lastSketchPoint.x)), i1 = G::indexOf (xToFreq (p.x));
    const double g0 = yToGain (lastSketchPoint.y), g1 = yToGain (p.y);
    const int lo = jlimit (0, G::size - 1, (int) std::floor (jmin (i0, i1))), hi = jlimit (0, G::size - 1, (int) std::ceil (jmax (i0, i1)));
    for (int i = lo; i <= hi; ++i)
    {
        const double t = std::abs (i1 - i0) < 1e-9 ? 1.0 : jlimit (0.0, 1.0, (i - i0) / (i1 - i0));
        sketchDb[(size_t) i] = g0 + (g1 - g0) * t;
        sketchDrawn[(size_t) i] = true;
    }
    lastSketchPoint = p;
    repaint();
}

int EQDisplay::applySketch (const std::vector<double>& target)
{
    return applyBands (eq::fitSketch (target, 12));
}

int EQDisplay::applyBands (const std::vector<eq::SketchBand>& fitted)
{
    // replace every band (one undo step: all these edits start within the undo merge window)
    for (int b = 0; b < kNumBands; ++b)
        if (isUsed (b)) setParam (b, "used", 0.0f);
    if (proc.soloBand.load() >= 0) proc.soloBand.store (-1);

    const float sc = proc.gainScale->load() * 0.01f;
    int created = 0;
    for (const auto& fb : fitted)
    {
        const int b = created;
        if (b >= kNumBands) break;
        setParam (b, "type", (float) fb.type);
        setParam (b, "freq", (float) jlimit (10.0, 30000.0, fb.freq));
        setParam (b, "gain", (float) jlimit (-30.0, 30.0, sc > 0.001f ? fb.gainDb / sc : 0.0));
        setParam (b, "q", (float) fb.q);
        setParam (b, "slope", 12.0f);
        setParam (b, "stereo", 0.0f);
        setParam (b, "dynon", 0.0f);
        setParam (b, "on", 1.0f);
        setParam (b, "used", 1.0f);
        ++created;
    }
    selectOnly (-1);
    repaint();
    return created;
}

void EQDisplay::showSketchOverlay (const std::vector<double>& drawnDb)
{
    sketchMode = true;
    for (int i = 0; i < eq::SketchGrid::size && i < (int) drawnDb.size(); ++i)
    {
        sketchDb[(size_t) i] = drawnDb[(size_t) i];
        sketchDrawn[(size_t) i] = true;
    }
    repaint();
}

void EQDisplay::drawSketch (Graphics& g)
{
    if (! sketchMode) return;
    auto a = plotArea();
    g.setColour (Colour (0xffff9f43).withAlpha (0.08f));
    g.fillRect (a);

    Path p;
    bool started = false;
    for (int i = 0; i < eq::SketchGrid::size; ++i)
    {
        if (! sketchDrawn[(size_t) i]) { started = false; continue; }
        const Point<float> pt (freqToX (eq::SketchGrid::freqAt (i)), gainToY (sketchDb[(size_t) i]));
        if (! started) { p.startNewSubPath (pt); started = true; } else p.lineTo (pt);
    }
    g.setColour (Colour (0xffff9f43));
    g.strokePath (p, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));

    auto banner = Rectangle<float> (a.getCentreX() - 300.0f, a.getY() + 30.0f, 600.0f, 22.0f);
    g.setColour (kPanel.withAlpha (0.94f));
    g.fillRoundedRectangle (banner, 4.0f);
    g.setColour (Colour (0xffff9f43));
    g.setFont (Font (FontOptions (12.0f, Font::bold)));
    g.drawText (u8 ("EQ Sketch : dessinez la courbe de gauche à droite, relâchez pour créer les bandes  •  Échap : quitter"),
                banner, Justification::centred);
}

EQDisplay::~EQDisplay()
{
    releaseTracks();
    proc.analyzerActive.store (false);
}

//==============================================================================
// Geometry

Rectangle<float> EQDisplay::computePlotArea() const
{
    const float bottom = 18.0f + (viewFlag ("showPiano") ? kPianoHeight : 0.0f);
    return getLocalBounds().toFloat().withTrimmedBottom (bottom).withTrimmedRight (38.0f).withTrimmedLeft (2.0f).withTrimmedTop (kZoneHeight);
}

bool EQDisplay::viewFlag (const char* name) const
{
    return (bool) proc.apvts.state.getProperty (name, false);
}

void EQDisplay::setViewFlag (const char* name, bool on)
{
    proc.apvts.state.setProperty (name, on, nullptr);
    resized();
    repaint();
}

void EQDisplay::showViewMenu()
{
    PopupMenu m;
    m.addSectionHeader ("Affichage");
    m.addItem (1, u8 ("Réinitialiser le zoom (10 Hz – 30 kHz)"), isZoomed());
    m.addItem (2, u8 ("Afficher le clavier (notes)"), true, viewFlag ("showPiano"));
    m.addItem (3, u8 ("Aimanter les fréquences aux notes"), true, viewFlag ("snapNotes"));
    m.addSeparator();
    m.addItem (4, u8 ("Réglages de l'analyseur…"));
    const auto clip = bandclip::fromText (SystemClipboard::getTextFromClipboard());
    m.addItem (5, clip.empty() ? u8 ("Coller des bandes (Ctrl+V)") : u8 ("Coller ") + String ((int) clip.size()) + u8 (" bande(s) (Ctrl+V)"), ! clip.empty());

    Component::SafePointer<EQDisplay> safe (this);
    m.showMenuAsync (PopupMenu::Options(), [safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) { safe->axis.lo = 10.0; safe->axis.hi = 30000.0; safe->repaint(); }
        if (r == 2) safe->setViewFlag ("showPiano", ! safe->viewFlag ("showPiano"));
        if (r == 3) safe->setViewFlag ("snapNotes", ! safe->viewFlag ("snapNotes"));
        if (r == 4) safe->showAnalyzerMenu();
        if (r == 5) safe->pasteBands();
    });
}

void EQDisplay::resized()
{
    plot = computePlotArea();
    auto a = plotArea();
    axis.x0 = a.getX();
    axis.width = jmax (1.0f, a.getWidth());
    sketchBtn.setBounds (Rectangle<int> ((int) a.getRight() - 112, (int) a.getBottom() - 30, 104, 24));
    matchBtn.setBounds (sketchBtn.getBounds().translated (-78, 0).withWidth (72));
    tracksBtn.setBounds (matchBtn.getBounds().translated (-78, 0));
    layoutTracksPanel();
    matchPanel.setBounds (Rectangle<int> ((int) a.getX() + 8, (int) a.getY() + 8, matchPanel.getWidth(), matchPanel.getHeight()));
}

float EQDisplay::freqToX (double f) const  { return (float) axis.toX (f); }
double EQDisplay::xToFreq (float x) const  { return axis.toFreq (x); }

double EQDisplay::range() const
{
    static const double r[] = { 3.0, 6.0, 12.0, 30.0 };
    return r[jlimit (0, 3, (int) proc.displayRange->load())];
}

float EQDisplay::gainToY (double g) const
{
    auto a = plotArea();
    return jmap ((float) g, (float) -range(), (float) range(), a.getBottom(), a.getY());
}

double EQDisplay::yToGain (float y) const
{
    auto a = plotArea();
    return jmap (y, a.getBottom(), a.getY(), (float) -range(), (float) range());
}

float EQDisplay::specToY (float db) const
{
    auto a = plotArea();
    return jlimit (a.getY(), a.getBottom(), jmap (db, specBottomDb(), specTopDb(), a.getBottom(), a.getY()));
}

//==============================================================================
// Analyzer settings (GUI preferences stored as properties of the saved state)

int EQDisplay::stateInt (const char* name, int def) const { return (int) proc.apvts.state.getProperty (name, def); }
void EQDisplay::setStateInt (const char* name, int v)     { proc.apvts.state.setProperty (name, v, nullptr); repaint(); }

namespace
{
const int    kOrders[]  = { 11, 12, 13, 14 };
const double kSmooth[]  = { 0.0, 1.0 / 12.0, 1.0 / 6.0, 1.0 / 3.0 };
const double kTilts[]   = { 0.0, 3.0, 4.5, 6.0 };
const float  kSpans[]   = { 60.0f, 90.0f, 120.0f };
const float  kFloors[]  = { -1000.0f, -90.0f, -72.0f, -60.0f };
}

eq::AnalyzerSettings EQDisplay::analyzerSettings() const
{
    eq::AnalyzerSettings s;
    s.order     = kOrders[jlimit (0, 3, stateInt ("anaRes", 1))];
    s.speed     = jlimit (0, 2, stateInt ("anaSpeed", 1));
    s.smoothOct = kSmooth[jlimit (0, 3, stateInt ("anaSmooth", 0))];
    s.tiltDb    = kTilts[jlimit (0, 3, stateInt ("anaTilt", 2))];
    return s;
}

float EQDisplay::specBottomDb() const { return specTopDb() - kSpans[jlimit (0, 2, stateInt ("anaSpan", 1))]; }
float EQDisplay::specFloorDb() const  { return kFloors[jlimit (0, 3, stateInt ("anaFloor", 0))]; }

void EQDisplay::showAnalyzerMenu()
{
    PopupMenu m, res, speed, smooth, tilt, span, floor;
    const char* resNames[]    = { "2048 points (rapide)", "4096 points", "8192 points", "16384 points (précis)" };
    const char* speedNames[]  = { "Rapide", "Moyenne", "Lente (moyennage)" };
    const char* smoothNames[] = { "Aucun", "1/12 octave", "1/6 octave", "1/3 octave" };
    const char* tiltNames[]   = { "0 dB/oct (brut)", "3 dB/oct", "4,5 dB/oct (bruit rose à plat)", "6 dB/oct" };
    const char* spanNames[]   = { "60 dB", "90 dB", "120 dB" };
    const char* floorNames[]  = { "Aucun", "-90 dB", "-72 dB", "-60 dB" };

    for (int i = 0; i < 4; ++i) res.addItem    (100 + i, u8 (resNames[i]),    true, stateInt ("anaRes", 1) == i);
    for (int i = 0; i < 3; ++i) speed.addItem  (200 + i, u8 (speedNames[i]),  true, stateInt ("anaSpeed", 1) == i);
    for (int i = 0; i < 4; ++i) smooth.addItem (300 + i, u8 (smoothNames[i]), true, stateInt ("anaSmooth", 0) == i);
    for (int i = 0; i < 4; ++i) tilt.addItem   (400 + i, u8 (tiltNames[i]),   true, stateInt ("anaTilt", 2) == i);
    for (int i = 0; i < 3; ++i) span.addItem   (500 + i, u8 (spanNames[i]),   true, stateInt ("anaSpan", 1) == i);
    for (int i = 0; i < 4; ++i) floor.addItem  (600 + i, u8 (floorNames[i]),  true, stateInt ("anaFloor", 0) == i);

    m.addSectionHeader ("Analyseur de spectre");
    m.addSubMenu (u8 ("Résolution (taille FFT)"), res);
    m.addSubMenu ("Vitesse", speed);
    m.addSubMenu (u8 ("Lissage fréquentiel"), smooth);
    m.addSubMenu ("Inclinaison", tilt);
    m.addSubMenu (u8 ("Échelle verticale"), span);
    m.addSubMenu ("Plancher visuel", floor);
    m.addSeparator();
    m.addItem (1, u8 ("Afficher les pics (Spectrum Grab)"), true, stateInt ("anaPeaks", 1) != 0);
    m.addItem (3, u8 ("Afficher le spectre du sidechain (orange)"), true, stateInt ("anaSide", 1) != 0);
    m.addItem (4, u8 ("Afficher la courbe de correction dynamique"), true, stateInt ("dynTrace", 1) != 0);
    m.addItem (2, u8 ("Geler le spectre"), true, isFrozen());

    Component::SafePointer<EQDisplay> safe (this);
    m.showMenuAsync (PopupMenu::Options(), [safe] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& s = *safe;
        if (r == 1) s.setStateInt ("anaPeaks", s.stateInt ("anaPeaks", 1) != 0 ? 0 : 1);
        else if (r == 2) s.setFrozen (! s.isFrozen());
        else if (r == 3) s.setStateInt ("anaSide", s.stateInt ("anaSide", 1) != 0 ? 0 : 1);
        else if (r == 4) s.setStateInt ("dynTrace", s.stateInt ("dynTrace", 1) != 0 ? 0 : 1);
        else if (r >= 600) s.setStateInt ("anaFloor", r - 600);
        else if (r >= 500) s.setStateInt ("anaSpan", r - 500);
        else if (r >= 400) s.setStateInt ("anaTilt", r - 400);
        else if (r >= 300) s.setStateInt ("anaSmooth", r - 300);
        else if (r >= 200) s.setStateInt ("anaSpeed", r - 200);
        else if (r >= 100) s.setStateInt ("anaRes", r - 100);
    });
}

//==============================================================================
// Peaks / Spectrum Grab

const eq::SpectrumAnalyzer* EQDisplay::peakSource() const
{
    const int mode = (int) proc.analyzerMode->load();
    if (mode == 0 || stateInt ("anaPeaks", 1) == 0) return nullptr;
    return mode == 1 ? &pre : &post;
}

int EQDisplay::hitPeak (Point<float> pos) const
{
    auto* src = peakSource();
    if (src == nullptr) return -1;
    int best = -1;
    float bestD = 12.0f;
    const auto& pk = src->peaks();
    for (int i = 0; i < (int) pk.size(); ++i)
    {
        const Point<float> p (freqToX (pk[(size_t) i].freq), specToY (pk[(size_t) i].db));
        const float d = p.getDistanceFrom (pos);
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void EQDisplay::drawPeaks (Graphics& g)
{
    auto* src = peakSource();
    if (src == nullptr) return;
    const auto& pk = src->peaks();
    for (int i = 0; i < (int) pk.size(); ++i)
    {
        const float x = freqToX (pk[(size_t) i].freq), y = specToY (pk[(size_t) i].db);
        const bool hot = i == hoveredPeak;
        Path tri;
        tri.addTriangle (x - 5.0f, y - 11.0f, x + 5.0f, y - 11.0f, x, y - 3.0f);
        g.setColour (hot ? Colour (0xffffd25a) : Colours::white.withAlpha (0.45f));
        g.fillPath (tri);
        if (hot)
        {
            const String s = fmtFreq (pk[(size_t) i].freq) + " (" + String (display::noteName (pk[(size_t) i].freq)) + u8 (")  •  cliquer-glisser pour créer une bande");
            g.setFont (Font (FontOptions (11.5f)));
            const float w = 30.0f + (float) s.length() * 6.0f;
            auto box = Rectangle<float> (x - w * 0.5f, y - 34.0f, w, 18.0f).constrainedWithin (plotArea());
            g.setColour (kPanel.withAlpha (0.94f));
            g.fillRoundedRectangle (box, 4.0f);
            g.setColour (Colour (0xffffd25a));
            g.drawText (s, box, Justification::centred);
        }
    }
}

// The selected band is dynamic but nothing moves: say why, and what to do.
void EQDisplay::drawDynamicHelp (Graphics& g)
{
    if (primary < 0 || sketchMode || draggingNodes) return;
    using S = PrismEQProcessor::DynamicState;
    const char* t = nullptr;
    switch (proc.dynamicState (primary))
    {
        case S::noRange:         t = "La Plage est à 0 dB : la bande ne peut pas bouger. Baissez la Plage, par exemple à -6 dB."; break;
        case S::noSidechain:     t = "Aucun sidechain branché. Dans Ableton, choisissez la piste du kick dans la section Sidechain du plugin."; break;
        case S::silentSidechain: t = "Aucun son n'arrive du sidechain. Lancez la lecture, et vérifiez la piste choisie dans Ableton."; break;
        case S::fitting:         t = "Calage du seuil : laissez jouer quelques secondes…"; break;
        case S::belowThreshold:  t = "Le son reste sous le Seuil : baissez-le, ou cliquez sur Caler."; break;
        case S::off: case S::ok: return;
    }
    const Font f (FontOptions (13.0f, Font::bold));
    const String s = String (primary + 1) + "  " + u8 (t);
    const float w = jmin (plot.getWidth() - 40.0f, GlyphArrangement::getStringWidth (f, s) + 28.0f);
    const Rectangle<float> box (plot.getCentreX() - w * 0.5f, plot.getBottom() - 122.0f, w, 26.0f);      // above the correction trace
    g.setColour (kAccent);
    g.fillRoundedRectangle (box, 8.0f);
    g.setColour (kInk);
    g.setFont (f);
    g.drawFittedText (s, box.toNearestInt().reduced (10, 0), Justification::centred, 1, 0.7f);
}

// Scrolling trace (last 5 s) of the dynamic correction of every dynamic band, in its colour:
// shows what the threshold / sidechain actually does (each kick or bass note = a dip).
void EQDisplay::drawDynamicTrace (Graphics& g)
{
    if (stateInt ("dynTrace", 1) == 0) return;
    std::vector<int> dynBands;
    float maxRange = 0.0f;
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& p = proc.bp[(size_t) b];
        if (isUsed (b) && p.on->load() > 0.5f && p.dynOn->load() > 0.5f && eq::hasGain ((int) p.type->load()) && std::abs (p.dyn->load()) > 0.05f)
        {
            dynBands.push_back (b);
            maxRange = jmax (maxRange, std::abs (p.dyn->load() * proc.gainScale->load() * 0.01f));
        }
    }
    if (dynBands.empty()) return;

    auto a = plotArea();
    auto box = Rectangle<float> (a.getX() + 8.0f, a.getBottom() - 86.0f, jmin (320.0f, a.getWidth() * 0.4f), 62.0f);
    g.setColour (kPanel.withAlpha (0.88f));
    g.fillRoundedRectangle (box, 8.0f);

    auto inner = box.reduced (8.0f, 6.0f);
    auto title = inner.removeFromTop (12.0f);
    const auto scale = inner.removeFromRight (36.0f);   // the trace never runs under its scale
    g.setFont (Font (FontOptions (10.5f)));
    g.setColour (kText);
    g.drawText (u8 ("Correction dynamique (5 s)"), title, Justification::centredLeft);

    const float range = jmax (1.0f, maxRange);
    const float zeroY = inner.getCentreY();
    auto yOf = [&] (float dbv) { return jlimit (inner.getY(), inner.getBottom(), zeroY - dbv / range * inner.getHeight() * 0.5f); };
    g.setColour (kGridStrong);
    g.drawHorizontalLine (roundToInt (zeroY), inner.getX(), inner.getRight());
    g.setColour (kText.withAlpha (0.6f));
    g.drawText ("-" + String (roundToInt (range)) + " dB", scale.withTop (scale.getBottom() - 11.0f), Justification::centredRight);

    for (size_t idx = 0; idx < dynBands.size(); ++idx)
    {
        const int b = dynBands[idx];
        Path p;
        for (int i = 0; i < kHistory; ++i)
        {
            const float v = dynHistory[(size_t) b][(size_t) ((historyPos + 1 + i) % kHistory)];
            const float x = inner.getX() + inner.getWidth() * (float) i / (float) (kHistory - 1);
            i == 0 ? p.startNewSubPath (x, yOf (v)) : p.lineTo (x, yOf (v));
        }
        g.setColour (bandColour (b));
        g.strokePath (p, PathStrokeType (1.5f));
        const float now = dynHistory[(size_t) b][(size_t) historyPos];
        g.setFont (Font (FontOptions (10.5f, Font::bold)));
        // current value of each band, right-aligned in the title row (up to 2 shown)
        if (idx < 2)
            g.drawText (String (b + 1) + " : " + fmtDb (now),
                        Rectangle<float> (title.getRight() - 70.0f * (float) (idx + 1), title.getY(), 70.0f, 12.0f),
                        Justification::centredRight);
    }
}

void EQDisplay::grabPeak (int i, const MouseEvent& e)
{
    auto* src = peakSource();
    if (src == nullptr || i < 0 || i >= (int) src->peaks().size()) return;
    const double f = src->peaks()[(size_t) i].freq;
    startNewBandDrag (f, 0.0, 4.0f);   // narrow bell, typical for taming a resonance: drag down to cut the peak
    ignoreUnused (e);
}

// Creates a band, selects it and keeps it under the mouse until the button is released.
void EQDisplay::startNewBandDrag (double f, double gain, float q)
{
    const int b = createBand (f, gain);
    if (b < 0) return;
    if (q != 1.0f) setParam (b, "q", q);
    selectOnly (b);
    draggingNodes = true;
    const auto& p = proc.bp[(size_t) b];
    dragStart[(size_t) b] = { p.freq->load(), p.gain->load(), p.q->load() };
    gesture (b, true);
}

//==============================================================================
// The curve itself and the width handles

Colour EQDisplay::bandColour (int b) const { return freqColour (proc.bp[(size_t) b].freq->load()); }

float EQDisplay::curveY (const std::vector<float>& curve, float x) const
{
    if (curve.size() < 2 || plot.getWidth() < 1.0f) return gainToY (0.0);
    const float pos = jlimit (0.0f, (float) (curve.size() - 1), (x - plot.getX()) / plot.getWidth() * (float) (curve.size() - 1));
    const size_t i = jmin (curve.size() - 2, (size_t) pos);
    return gainToY (curve[i] + (curve[i + 1] - curve[i]) * (pos - (float) i));
}

bool EQDisplay::hitCurve (Point<float> pos) const
{
    return plot.contains (pos) && std::abs (curveY (total, pos.x) - pos.y) < 9.0f;
}

bool EQDisplay::hasWidthHandles (int b) const
{
    if (b < 0 || ! isUsed (b) || numSelected() != 1) return false;
    const int t = (int) proc.bp[(size_t) b].type->load();
    return t == eq::Bell || t == eq::Notch || t == eq::BandPass;
}

// Handles sit at the edges of the band (half bandwidth on each side), plus a margin so that they
// never hide under the node of a very narrow band.
static constexpr float kHandleMargin = 16.0f;

Point<float> EQDisplay::handlePos (int b, int dir) const
{
    const auto& p = proc.bp[(size_t) b];
    const double halfOct = std::asinh (1.0 / (2.0 * p.q->load())) / std::log (2.0);
    const float pxPerOct = freqToX (2000.0) - freqToX (1000.0);
    const float x = freqToX (p.freq->load()) + (float) dir * (kHandleMargin + (float) halfOct * pxPerOct);
    const float y = (int) p.type->load() == eq::Bell ? curveY (bandCurve[(size_t) b], x) : gainToY (0.0);
    return { x, jlimit (plot.getY() + 4.0f, plot.getBottom() - 4.0f, y) };
}

int EQDisplay::hitHandle (Point<float> pos) const
{
    if (! hasWidthHandles (primary)) return 0;
    for (int dir : { -1, 1 })
        if (handlePos (primary, dir).getDistanceFrom (pos) < 10.0f) return dir;
    return 0;
}

bool EQDisplay::isUsed (int b) const { return proc.bp[(size_t) b].used->load() > 0.5f; }

Point<float> EQDisplay::nodePos (int b) const
{
    const auto& p = proc.bp[(size_t) b];
    const int type = (int) p.type->load();
    const float g = eq::hasGain (type) ? p.gain->load() * proc.gainScale->load() * 0.01f : 0.0f;
    auto a = plotArea();
    return { freqToX (p.freq->load()), jlimit (a.getY(), a.getBottom(), gainToY (g)) };
}

int EQDisplay::hitNode (Point<float> pos) const
{
    int best = -1;
    float bestD = 11.0f;
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! isUsed (b)) continue;
        const float d = nodePos (b).getDistanceFrom (pos);
        if (d < bestD || (d <= 11.0f && b == primary)) { bestD = d; best = b; }
    }
    return best;
}

//==============================================================================
// Parameters

void EQDisplay::setParam (int b, const char* name, float v)
{
    if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (b, name)))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
}

void EQDisplay::setParamNoGesture (int b, const char* name, float v)
{
    if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (b, name)))
        p->setValueNotifyingHost (p->convertTo0to1 (v));
}

void EQDisplay::gesture (int b, bool begin)
{
    for (auto* n : { "freq", "gain", "q" })
        if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (b, n)))
        {
            if (begin) p->beginChangeGesture();
            else       p->endChangeGesture();
        }
}

//==============================================================================
// Selection

int EQDisplay::numSelected() const
{
    int n = 0;
    for (int b = 0; b < kNumBands; ++b) n += (selected[(size_t) b] && isUsed (b)) ? 1 : 0;
    return n;
}

void EQDisplay::setPrimary (int b)
{
    if (b == primary) return;
    primary = b;
    if (onSelectionChanged) onSelectionChanged (b);
}

void EQDisplay::selectOnly (int b)
{
    selected.fill (false);
    if (b >= 0) selected[(size_t) b] = true;
    setPrimary (b);
    repaint();
}

int EQDisplay::createBand (double f, double g)
{
    for (int b = 0; b < kNumBands; ++b)
    {
        if (isUsed (b)) continue;

        const float sc = proc.gainScale->load() * 0.01f;
        setParam (b, "type", (float) eq::Bell);
        setParam (b, "freq", (float) jlimit (10.0, 30000.0, f));
        setParam (b, "gain", (float) jlimit (-30.0, 30.0, sc > 0.001f ? g / sc : 0.0));
        setParam (b, "q", 1.0f);
        setParam (b, "slope", 12.0f);
        setParam (b, "stereo", 0.0f);
        setParam (b, "dyn", 0.0f);
        setParam (b, "thr", -30.0f);
        setParam (b, "on", 1.0f);
        setParam (b, "used", 1.0f);
        return b;
    }
    return -1;
}

void EQDisplay::deleteBand (int b)
{
    if (b < 0) return;
    if (proc.soloBand.load() == b) proc.soloBand.store (-1);
    setParam (b, "used", 0.0f);
    selected[(size_t) b] = false;
    if (primary == b) setPrimary (-1);
    if (hovered == b) hovered = -1;
    repaint();
}

void EQDisplay::deleteSelected()
{
    for (int b = 0; b < kNumBands; ++b)
        if (selected[(size_t) b] && isUsed (b)) deleteBand (b);
    if (primary >= 0 && ! isUsed (primary)) setPrimary (-1);
}

int EQDisplay::copySelected()
{
    std::vector<bandclip::Band> bands;
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! selected[(size_t) b] || ! isUsed (b)) continue;
        bandclip::Band band;
        for (auto* f : bandclip::fields())
            if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (b, f)))
                band[f] = p->convertFrom0to1 (p->getValue());
        bands.push_back (band);
    }
    if (! bands.empty()) SystemClipboard::copyTextToClipboard (bandclip::toText (bands));
    return (int) bands.size();
}

int EQDisplay::pasteBands()
{
    const auto bands = bandclip::fromText (SystemClipboard::getTextFromClipboard());
    if (bands.empty()) return 0;
    selected.fill (false);
    int pasted = 0, first = -1;
    for (const auto& band : bands)
    {
        int slot = -1;
        for (int b = 0; b < kNumBands; ++b) if (! isUsed (b)) { slot = b; break; }
        if (slot < 0) break;   // all 24 bands in use
        for (const auto& [k, v] : band) setParam (slot, k.toRawUTF8(), v);
        setParam (slot, "used", 1.0f);
        selected[(size_t) slot] = true;
        if (first < 0) first = slot;
        ++pasted;
    }
    setPrimary (first);
    repaint();
    return pasted;
}

void EQDisplay::showBandMenu (int b)
{
    const auto& p = proc.bp[(size_t) b];
    const int type = (int) p.type->load(), mode = (int) p.stereo->load();
    const int nSel = numSelected();

    PopupMenu m, types, slopes, st;
    for (int i = 0; i < PrismEQProcessor::typeNames().size(); ++i)   types.addItem (100 + i, PrismEQProcessor::typeNames()[i], true, i == type);
    for (int i = 0; i < PrismEQProcessor::slopeNames().size(); ++i)  slopes.addItem (200 + i, PrismEQProcessor::slopeNames()[i], i < eq::kBrickwall || eq::isCut (type), std::abs (p.slope->load() - eq::slopeDb[i]) < 0.05);
    for (int i = 0; i < PrismEQProcessor::stereoNames().size(); ++i) st.addItem (300 + i, PrismEQProcessor::stereoNames()[i], true, i == mode);

    m.addSectionHeader ("Bande " + String (b + 1));
    m.addSubMenu ("Type", types);
    m.addSubMenu ("Pente", slopes, eq::hasSlope (type));
    m.addSubMenu (u8 ("Placement stéréo"), st);
    m.addSeparator();
    m.addItem (1, p.on->load() > 0.5f ? u8 ("Désactiver (bypass)") : u8 ("Activer"));
    m.addItem (4, u8 ("Solo (écoute isolée)"), eq::BandSolo::soloable (type), proc.soloBand.load() == b);
    m.addItem (5, u8 ("Dynamique"), eq::hasGain (type), p.dynOn->load() > 0.5f);
    m.addItem (6, nSel > 1 && selected[(size_t) b] ? u8 ("Copier les ") + String (nSel) + u8 (" bandes (Ctrl+C)") : u8 ("Copier la bande (Ctrl+C)"));
    m.addItem (2, "Supprimer");
    if (nSel > 1 && selected[(size_t) b])
        m.addItem (3, u8 ("Supprimer les ") + String (nSel) + u8 (" bandes sélectionnées"));

    Component::SafePointer<EQDisplay> safe (this);
    m.showMenuAsync (PopupMenu::Options(), [safe, b] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& self = *safe;
        if (r >= 300)      self.setParam (b, "stereo", (float) (r - 300));
        else if (r >= 200) self.setParam (b, "slope", (float) eq::slopeFromIndex (r - 200).db);
        else if (r >= 100) self.setParam (b, "type", (float) (r - 100));
        else if (r == 1)   self.setParam (b, "on", self.proc.bp[(size_t) b].on->load() > 0.5f ? 0.0f : 1.0f);
        else if (r == 2)   self.deleteBand (b);
        else if (r == 3)   self.deleteSelected();
        else if (r == 4)   self.proc.soloBand.store (self.proc.soloBand.load() == b ? -1 : b);
        else if (r == 6)   self.copySelected();
        else if (r == 5)
        {
            const bool turnOn = self.proc.bp[(size_t) b].dynOn->load() < 0.5f;
            self.setParam (b, "dynon", turnOn ? 1.0f : 0.0f);
            if (turnOn) self.proc.dynamicTurnedOn (b);
        }
        self.repaint();
    });
}

//==============================================================================
// Mouse

void EQDisplay::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    if (sketchMode)
    {
        if (e.mods.isPopupMenu()) { setSketchMode (false); return; }
        std::fill (sketchDrawn.begin(), sketchDrawn.end(), false);
        sketching = true;
        lastSketchPoint = e.position;
        sketchTo (e.position);
        return;
    }
    const int hit = hitNode (e.position);
    const bool ctrl = e.mods.isCommandDown();

    if (e.mods.isPopupMenu())
    {
        if (hit >= 0)
        {
            if (! selected[(size_t) hit]) selectOnly (hit);
            else setPrimary (hit);
            showBandMenu (hit);
        }
        else
        {
            showViewMenu();
        }
        return;
    }

    if (hit < 0 && ! ctrl)
    {
        if (const int spot = hitSpot (e.position); spot >= 0)   // collision marker: carve there
        {
            startNewBandDrag (spots[(size_t) spot].freq, 0.0, 1.5f);
            hoveredSpot = -1;
            return;
        }
        const int pk = hitPeak (e.position);
        if (pk >= 0) { grabPeak (pk, e); hoveredPeak = -1; return; }   // Spectrum Grab

        if (const int dir = hitHandle (e.position))
        {
            draggedHandle = dir;
            handleBand = primary;
            handleGrabOffset = e.position.x - handlePos (primary, dir).x;
            if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (handleBand, "q"))) p->beginChangeGesture();
            return;
        }
        if (hitCurve (e.position))   // a band is created as soon as the mouse moves (a simple click does nothing)
        {
            selectOnly (-1);
            pendingCurveGrab = true;
            return;
        }
    }

    if (hit < 0)
    {
        // start a lasso; a plain click on empty space clears the selection
        if (! ctrl) selectOnly (-1);
        lassoActive = true;
        lasso = Rectangle<float> (e.position, e.position);
        return;
    }

    if (e.mods.isAltDown()) { deleteBand (hit); return; }

    if (ctrl)
    {
        // toggle in / out of the selection
        selected[(size_t) hit] = ! selected[(size_t) hit];
        if (selected[(size_t) hit]) setPrimary (hit);
        else if (primary == hit)
        {
            int next = -1;
            for (int b = 0; b < kNumBands; ++b) if (selected[(size_t) b] && isUsed (b)) { next = b; break; }
            setPrimary (next);
        }
        repaint();
        if (! selected[(size_t) hit]) return;
    }
    else if (! selected[(size_t) hit])
    {
        selectOnly (hit);
    }
    else
    {
        setPrimary (hit);   // keep the multi-selection to drag it as a group
    }

    // start dragging every selected band
    draggingNodes = true;
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! selected[(size_t) b] || ! isUsed (b)) continue;
        const auto& p = proc.bp[(size_t) b];
        dragStart[(size_t) b] = { p.freq->load(), p.gain->load(), p.q->load() };
        gesture (b, true);
    }
}

void EQDisplay::mouseDrag (const MouseEvent& e)
{
    mousePos = e.position;
    if (sketching) { sketchTo (e.position.withX (jlimit (plotArea().getX(), plotArea().getRight(), e.position.x))); return; }

    if (draggedHandle != 0)
    {
        // distance between the node and the handle -> bandwidth -> Q
        const float pxPerOct = freqToX (2000.0) - freqToX (1000.0);
        const float dist = (float) draggedHandle * (e.position.x - handleGrabOffset - freqToX (proc.bp[(size_t) handleBand].freq->load()));
        const double halfOct = jmax (0.01, (double) ((dist - kHandleMargin) / pxPerOct));
        setParamNoGesture (handleBand, "q", (float) jlimit (0.1, 40.0, 1.0 / (2.0 * std::sinh (halfOct * std::log (2.0)))));
        repaint();
        return;
    }
    if (pendingCurveGrab)
    {
        if (e.getDistanceFromDragStart() < 3) return;
        pendingCurveGrab = false;
        double f = xToFreq (e.mouseDownPosition.x);
        if (viewFlag ("snapNotes")) f = display::snapToNote (f);
        startNewBandDrag (f, 0.0, 1.0f);
        hoveredCurve = false;
    }

    if (lassoActive)
    {
        lasso = Rectangle<float> (e.mouseDownPosition, e.position);
        repaint();
        return;
    }
    if (! draggingNodes) return;

    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const auto d = (e.position - e.mouseDownPosition) * fine;
    const float sc = proc.gainScale->load() * 0.01f;
    // vertical pixels -> dB of displayed gain (linear axis)
    const double dbPerPixel = 2.0 * range() / jmax (1.0f, plotArea().getHeight());

    for (int b = 0; b < kNumBands; ++b)
    {
        if (! selected[(size_t) b] || ! isUsed (b)) continue;
        const auto& s = dragStart[(size_t) b];
        const int type = (int) proc.bp[(size_t) b].type->load();

        double f = jlimit (10.0, 30000.0, xToFreq (freqToX (s.freq) + d.x));
        if (viewFlag ("snapNotes") && ! e.mods.isShiftDown()) f = jlimit (10.0, 30000.0, display::snapToNote (f));
        setParamNoGesture (b, "freq", (float) f);
        if (eq::hasGain (type))
        {
            const double dispDelta = -d.y * dbPerPixel;
            setParamNoGesture (b, "gain", (float) jlimit (-30.0, 30.0, sc > 0.001f ? s.gain + dispDelta / sc : (double) s.gain));
        }
        else
        {
            setParamNoGesture (b, "q", (float) jlimit (0.025, 40.0, s.q * std::pow (2.0, -d.y / 40.0)));
        }
    }
    repaint();
}

void EQDisplay::mouseUp (const MouseEvent& e)
{
    if (sketching)
    {
        sketching = false;
        // target: the drawn part (gaps between drawn points interpolated), 0 dB outside it
        using G = eq::SketchGrid;
        int first = -1, last = -1;
        for (int i = 0; i < G::size; ++i) if (sketchDrawn[(size_t) i]) { if (first < 0) first = i; last = i; }
        if (first >= 0 && last - first >= 2)
        {
            std::vector<double> target ((size_t) G::size, 0.0);
            int prev = first;
            for (int i = first; i <= last; ++i)
            {
                if (sketchDrawn[(size_t) i]) { target[(size_t) i] = sketchDb[(size_t) i]; prev = i; continue; }
                int next = i;
                while (next <= last && ! sketchDrawn[(size_t) next]) ++next;
                const double t = (i - prev) / (double) (next - prev);
                target[(size_t) i] = sketchDb[(size_t) prev] + (sketchDb[(size_t) next] - sketchDb[(size_t) prev]) * t;
            }
            applySketch (target);
        }
        setSketchMode (false);
        return;
    }

    pendingCurveGrab = false;
    if (draggedHandle != 0)
    {
        if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (handleBand, "q"))) p->endChangeGesture();
        draggedHandle = 0;
        handleBand = -1;
    }

    if (draggingNodes)
    {
        for (int b = 0; b < kNumBands; ++b)
            if (selected[(size_t) b] && isUsed (b)) gesture (b, false);
        draggingNodes = false;
    }

    if (lassoActive)
    {
        lassoActive = false;
        if (lasso.getWidth() > 3.0f || lasso.getHeight() > 3.0f)
        {
            const bool add = e.mods.isCommandDown();
            if (! add) selected.fill (false);
            int first = -1;
            for (int b = 0; b < kNumBands; ++b)
                if (isUsed (b) && lasso.contains (nodePos (b)))
                {
                    selected[(size_t) b] = true;
                    if (first < 0) first = b;
                }
            if (primary < 0 || ! selected[(size_t) primary]) setPrimary (first);
        }
        repaint();
    }
}

void EQDisplay::mouseMove (const MouseEvent& e)
{
    mousePos = e.position;
    mouseInside = true;
    const int h = hitNode (e.position);
    if (h != hovered) hovered = h;
    hoveredSpot = h < 0 && ! sketchMode ? hitSpot (e.position) : -1;
    hoveredPeak = h < 0 && hoveredSpot < 0 ? hitPeak (e.position) : -1;
    const bool free = h < 0 && hoveredSpot < 0 && hoveredPeak < 0 && ! sketchMode;
    hoveredHandle = free ? hitHandle (e.position) : 0;
    hoveredCurve = free && hoveredHandle == 0 && hitCurve (e.position);
    setMouseCursor (hoveredHandle != 0 ? MouseCursor::LeftRightResizeCursor
                    : h >= 0 || hoveredSpot >= 0 || hoveredPeak >= 0 || hoveredCurve ? MouseCursor::PointingHandCursor : MouseCursor::CrosshairCursor);
    repaint();
}

void EQDisplay::mouseExit (const MouseEvent&)
{
    hovered = -1;
    hoveredHandle = 0;
    hoveredSpot = -1;
    hoveredCurve = false;
    mouseInside = false;
    repaint();
}

void EQDisplay::mouseDoubleClick (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const int hit = hitNode (e.position);
    if (hit >= 0)
    {
        // double-click on a node switches the band on / off
        setParam (hit, "on", proc.bp[(size_t) hit].on->load() > 0.5f ? 0.0f : 1.0f);
        return;
    }
    pendingCurveGrab = false;
    if (draggedHandle != 0 || ! plotArea().contains (e.position)) return;

    double f = xToFreq (e.position.x);
    if (viewFlag ("snapNotes")) f = display::snapToNote (f);
    lassoActive = false;
    startNewBandDrag (f, yToGain (e.position.y), 1.0f);   // can be adjusted straight away, button still down
}

void EQDisplay::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    const float delta = w.deltaY != 0.0f ? w.deltaY : w.deltaX;

    if (e.mods.isCommandDown())   // horizontal zoom around the mouse
    {
        axis.zoomAround (e.position.x, std::pow (2.0, -delta * 1.5), 10.0, 30000.0);
        repaint();
        return;
    }
    if (e.mods.isAltDown())       // scroll the zoomed view
    {
        axis.pan (-delta * 150.0, 10.0, 30000.0);
        repaint();
        return;
    }
    const float factor = std::pow (2.0f, delta * 1.5f);
    const bool slopeMode = e.mods.isShiftDown();

    auto changeQ = [&] (int b)
    {
        if (slopeMode)   // slope: one wheel notch = a third of an old step
        {
            const int type = (int) proc.bp[(size_t) b].type->load();
            if (! eq::hasSlope (type)) return;
            const double from = eq::slopeToNorm (eq::isCut (type) ? (double) proc.bp[(size_t) b].slope->load() : eq::effectiveSlope (type, eq::Slope (proc.bp[(size_t) b].slope->load())));
            const double lo = eq::isBandShaped (type) ? 0.125 : 0.0, hi = eq::isCut (type) ? 1.0 : 0.875;
            double to = from + delta * 0.17;
            if (from >= 0.875 && delta > 0.0f) to = 1.0;          // 96 -> Brickwall and back in one notch
            if (from >= 1.0 && delta < 0.0f)   to = 0.875;
            setParam (b, "slope", (float) eq::slopeFromNorm (jlimit (lo, hi, to)));
            return;
        }
        setParam (b, "q", jlimit (0.025f, 40.0f, proc.bp[(size_t) b].q->load() * factor));
    };

    if (hovered >= 0 && ! selected[(size_t) hovered]) changeQ (hovered);
    else if (hovered >= 0 || numSelected() > 0)
    {
        for (int b = 0; b < kNumBands; ++b)
            if (selected[(size_t) b] && isUsed (b)) changeQ (b);
    }
    repaint();
}

bool EQDisplay::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey)
    {
        if (numSelected() == 0) return false;
        deleteSelected();
        return true;
    }
    if (k == KeyPress ('a', ModifierKeys::commandModifier, 0))
    {
        for (int b = 0; b < kNumBands; ++b) selected[(size_t) b] = isUsed (b);
        if (primary < 0)
            for (int b = 0; b < kNumBands; ++b) if (selected[(size_t) b]) { setPrimary (b); break; }
        repaint();
        return true;
    }
    if (k == KeyPress::escapeKey)
    {
        if (sketchMode) { setSketchMode (false); return true; }
        selectOnly (-1);
        return true;
    }
    if (k == KeyPress ('c', ModifierKeys::commandModifier, 0)) return copySelected() > 0;
    if (k == KeyPress ('v', ModifierKeys::commandModifier, 0)) return pasteBands() > 0;
    return false;
}

void EQDisplay::timerCallback()
{
    const int mode = (int) proc.analyzerMode->load();
    proc.analyzerActive.store (mode != 0 || learningRef || learningSrc);   // EQ Match needs the audio too
    const double sr = proc.currentSampleRate.load();
    pre.pull (proc.preFifo);
    post.pull (proc.postFifo);
    side.pull (proc.scFifo);
    const auto settings = analyzerSettings();
    if (mode == 1 || mode == 3) pre.compute (sr, settings);
    if (mode == 2 || mode == 3) post.compute (sr, settings);
    if (mode != 0 && proc.sidechainConnected.load()) side.compute (sr, settings);

    // dynamic correction history: keep the strongest value of each band since the last frame
    if (matchPanel.isVisible() && (learningRef || learningSrc || (getTimerInterval() > 0 && ++matchStatusTick % 10 == 0))) updateMatchStatus();
    historyPos = (historyPos + 1) % kHistory;
    for (int b = 0; b < kNumBands; ++b)
        dynHistory[(size_t) b][(size_t) historyPos] = proc.dynHoldDb[(size_t) b].exchange (0.0f);
    if (! mouseInside) hoveredPeak = -1;

    // bands deleted elsewhere (automation, state load) leave the selection
    for (int b = 0; b < kNumBands; ++b)
        if (selected[(size_t) b] && ! isUsed (b)) selected[(size_t) b] = false;
    if (primary >= 0 && ! isUsed (primary)) setPrimary (-1);
    if (computePlotArea() != plot) resized();   // the piano strip came or went (project or preset loaded)
    animate();
    if (tracksOn && ++tracksTick % 3 == 0) updateTracks (0.1);
    repaint();
}

void EQDisplay::animate()
{
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto i = (size_t) b;
        const bool used = isUsed (b);
        if (used && ! wasUsed[i]) { nodePulse[i] = 1.0f; nodeGrow[i] = 0.0f; }   // a band is born: expanding ring
        wasUsed[i] = used;
        if (! used) { nodePulse[i] = nodeEnergy[i] = 0.0f; continue; }

        const float target = (draggingNodes && selected[i]) ? 1.0f : b == hovered ? 0.8f : selected[i] ? 0.6f : 0.0f;
        nodeGrow[i] += (target - nodeGrow[i]) * 0.4f;
        nodePulse[i] = jmax (0.0f, nodePulse[i] - 0.07f);

        // the halo of a node breathes with the sound at its frequency
        const float lvl = proc.bp[i].on->load() > 0.5f ? spectrumLevelAt (proc.bp[i].freq->load()) : -200.0f;
        const float e = jlimit (0.0f, 1.0f, (lvl + 66.0f) / 54.0f);
        nodeEnergy[i] += (e - nodeEnergy[i]) * (e > nodeEnergy[i] ? 0.6f : 0.15f);
    }
}

//==============================================================================
// Drawing

void EQDisplay::computeCurves()
{
    auto a = plotArea();
    const int cols = jmax (2, (int) (a.getWidth() / 2.0f) + 1);
    colFreq.resize ((size_t) cols);
    total.assign ((size_t) cols, 0.0f);
    for (int c = 0; c < cols; ++c)
        colFreq[(size_t) c] = xToFreq (a.getX() + a.getWidth() * (float) c / (float) (cols - 1));

    const double sr = proc.currentSampleRate.load();
    const float sc = proc.gainScale->load() * 0.01f;

    for (int b = 0; b < kNumBands; ++b)
    {
        auto& v = bandCurve[(size_t) b];
        const auto& p = proc.bp[(size_t) b];
        if (p.used->load() < 0.5f) { v.clear(); continue; }

        const int type = (int) p.type->load();
        const double g = (double) p.gain->load() * sc + (double) proc.dynGainDb[(size_t) b].load();
        const auto cas = eq::design (type, p.freq->load(), g, p.q->load(), eq::Slope (p.slope->load()), sr);
        const eq::AnalogCurve analogCurve (type, p.freq->load(), g, p.q->load(), eq::Slope (p.slope->load()));
        const bool on = p.on->load() > 0.5f;
        // the curve shows what the running engine does: digital IIR in zero-latency mode,
        // the analog prototype in Natural / Linear (FIR) modes
        const bool analog = proc.getActivePhaseMode() != 0 && type != eq::AllPass;

        v.resize ((size_t) cols);
        for (int c = 0; c < cols; ++c)
        {
            const double f = colFreq[(size_t) c];
            if (f >= sr * 0.5) v[(size_t) c] = v[(size_t) jmax (0, c - 1)];
            else v[(size_t) c] = (float) (analog ? analogCurve.db (f)
                                                 : eq::magnitudeDb (cas, f, sr));
            if (on) total[(size_t) c] += v[(size_t) c];
        }
    }
}

void EQDisplay::drawGrid (Graphics& g)
{
    auto a = plotArea();
    g.setColour (kPlot);
    g.fillRect (a);

    g.setFont (Font (FontOptions (11.0f)));
    for (double dec = 1.0; dec <= 10000.0; dec *= 10.0)
        for (int m = 1; m <= 9; ++m)
        {
            const double f = dec * m;
            if (f < axis.lo || f > axis.hi) continue;
            const float x = freqToX (f);
            g.setColour (m == 1 ? kGridStrong.withAlpha (0.6f) : kGrid);
            g.drawVerticalLine (roundToInt (x), a.getY(), a.getBottom());
        }
    for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        if (f < axis.lo || f > axis.hi) continue;
        const float x = freqToX (f);
        g.setColour (kText.withAlpha (0.7f));
        const String s = f >= 1000.0 ? String ((int) (f / 1000.0)) + "k" : String ((int) f);
        const float labelY = a.getBottom() + 2.0f + (viewFlag ("showPiano") ? kPianoHeight : 0.0f);
        g.drawText (s, Rectangle<float> (x - 20.0f, labelY, 40.0f, 14.0f), Justification::centred);
    }

    const double r = range();
    const double step = r <= 3.0 ? 1.0 : r <= 6.0 ? 2.0 : r <= 12.0 ? 3.0 : 6.0;
    for (double d = -r; d <= r + 1e-6; d += step)
    {
        const float y = gainToY (d);
        g.setColour (std::abs (d) < 1e-6 ? kGridStrong.brighter (0.3f) : kGrid);
        g.drawHorizontalLine (roundToInt (y), a.getX(), a.getRight());
        g.setColour (kText.withAlpha (0.7f));
        g.drawText ((d > 0 ? "+" : "") + String ((int) d), Rectangle<float> (a.getRight() + 2.0f, y - 7.0f, 34.0f, 14.0f), Justification::centredLeft);
    }
}

void EQDisplay::drawSpectrum (Graphics& g, const eq::SpectrumAnalyzer& an, Colour c, bool prism)
{
    auto a = plotArea();
    const double sr = proc.currentSampleRate.load();
    const int N = an.fftSize();
    const float floorDb = specFloorDb();
    Path p;
    bool started = false;

    for (float x = a.getX(); x <= a.getRight(); x += 1.5f)
    {
        const double b0 = jlimit (1.0, (double) (N / 2), xToFreq (x) * N / sr);
        const double b1 = jlimit (1.0, (double) (N / 2), xToFreq (x + 1.5f) * N / sr);
        float m;
        if (b1 - b0 < 1.0)
        {
            m = an.levelAt (xToFreq (x), sr);
        }
        else
        {
            m = -120.0f;
            for (int k = (int) b0; k <= (int) b1; ++k) m = jmax (m, an.dbAt (k));
        }
        const float y = specToY (m < floorDb ? specBottomDb() : m);
        if (! started) { p.startNewSubPath (x, y); started = true; }
        else p.lineTo (x, y);
    }
    if (! started) return;

    Path fill (p);
    fill.lineTo (a.getRight(), a.getBottom());
    fill.lineTo (a.getX(), a.getBottom());
    fill.closeSubPath();
    if (prism) g.setGradientFill (prismGradient (0.20f)); else g.setColour (c.withAlpha (0.13f));
    g.fillPath (fill);
    if (prism) g.setGradientFill (prismGradient (0.60f)); else g.setColour (c.withAlpha (0.45f));
    g.strokePath (p, PathStrokeType (1.0f));
}

float EQDisplay::spectrumLevelAt (double freq) const
{
    const int mode = (int) proc.analyzerMode->load();
    if (mode == 0) return -1000.0f;
    const auto& an = (mode == 1) ? pre : post;
    return an.levelAt (freq, proc.currentSampleRate.load());
}

void EQDisplay::drawReadout (Graphics& g, int b)
{
    const auto& p = proc.bp[(size_t) b];
    const int type = (int) p.type->load();
    const double f = p.freq->load();
    String s = fmtFreq (f) + " (" + String (display::noteName (f)) + ")";
    if (eq::hasGain (type)) s << "   " << fmtDb (p.gain->load());
    s << "   Q " << String (p.q->load(), 2);
    const double slopeValue = eq::effectiveSlope (type, eq::Slope (p.slope->load()));
    if (eq::hasSlope (type) && (eq::isCut (type) || std::abs (slopeValue - 12.0) > 0.05))
        s << "   " << (eq::isCut (type) && p.slope->load() > 108.0f ? String ("Brickwall") : (std::abs (slopeValue - std::round (slopeValue)) < 0.05 ? String (roundToInt (slopeValue)) : String (slopeValue, 1)) + " dB/oct");
    const float dyn = proc.dynGainDb[(size_t) b].load();
    if (std::abs (dyn) > 0.05f) s << "   dyn " << fmtDb (dyn);
    if (p.on->load() < 0.5f) s << u8 ("   (désactivée)");

    auto pos = nodePos (b);
    g.setFont (Font (FontOptions (12.0f)));
    const float w = 24.0f + (float) s.length() * 6.6f;
    Rectangle<float> box (pos.x - w * 0.5f, pos.y - 44.0f, w, 22.0f);
    if (box.getY() < plotArea().getY()) box.setY (pos.y + 22.0f);
    box = box.constrainedWithin (plotArea());
    g.setColour (kPanel.withAlpha (0.94f));
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (bandColour (b));
    g.drawRoundedRectangle (box, 6.0f, 1.2f);
    g.setColour (Colours::white);
    g.drawText (s, box, Justification::centred);
}

void EQDisplay::drawCursorInfo (Graphics& g)
{
    auto a = plotArea();
    if (! mouseInside || hovered >= 0 || hoveredSpot >= 0 || hoveredPeak >= 0 || hoveredHandle != 0 || draggedHandle != 0 || draggingNodes || lassoActive || ! a.contains (mousePos)) return;

    const double f = xToFreq (mousePos.x);
    String s = fmtFreq (f) + "   " + String (display::noteName (f));
    const int cents = display::centsOff (f);
    if (cents != 0) s << (cents > 0 ? " +" : " ") << cents << " c";
    s << "   " << fmtDb (yToGain (mousePos.y));
    const float lvl = spectrumLevelAt (f);
    if (lvl > -200.0f) s << "   spectre " << String (roundToInt (lvl)) << " dB";
    for (const auto& z : zones())
        if (f >= z.lo && f < z.hi) s << "    " << u8 (z.name) << " : " << u8 (z.hint);

    g.setColour (Colours::white.withAlpha (0.12f));
    g.drawVerticalLine (roundToInt (mousePos.x), a.getY(), a.getBottom());

    g.setFont (Font (FontOptions (11.5f)));
    g.setColour (kText);
    g.drawText (s, Rectangle<float> (a.getX() + 8.0f, a.getY() + 4.0f, 640.0f, 16.0f), Justification::centredLeft);
}

void EQDisplay::drawHint (Graphics& g)
{
    if (! mouseInside) return;
    auto a = plotArea();
    String s;
    if (hoveredSpot >= 0 && ! draggingNodes) s = spotHint();
    else if (draggingNodes)         s = u8 ("Maj : réglage fin");
    else if (hovered >= 0)          s = u8 ("Glisser : déplacer  •  Molette : largeur  •  Maj+molette : pente  •  Double-clic : on/off  •  Alt+clic : supprimer  •  Clic droit : options");
    else if (hoveredHandle != 0 || draggedHandle != 0) s = u8 ("Glisser : élargir ou resserrer la bande");
    else if (hoveredCurve)          s = u8 ("Tirez la courbe vers le haut ou le bas : une bande se crée ici");
    else                            s = u8 ("Tirez la courbe pour créer une bande  •  Glisser dans le vide : sélection  •  Ctrl+molette : zoom  •  Clic droit : affichage");

    g.setFont (Font (FontOptions (11.0f)));
    g.setColour (kText.withAlpha (0.85f));
    g.drawText (s, Rectangle<float> (a.getX() + 8.0f, a.getBottom() - 18.0f, a.getWidth() - 294.0f, 16.0f), Justification::centredLeft);
}

// Horizontal gradient of the frequency colours, following the zoom.
ColourGradient EQDisplay::prismGradient (float alpha) const
{
    ColourGradient cg (freqColour (axis.lo).withAlpha (alpha), plot.getX(), 0.0f, freqColour (axis.hi).withAlpha (alpha), plot.getRight(), 0.0f, false);
    for (int i = 1; i < 14; ++i)
    {
        const double t = i / 14.0;
        cg.addColour (t, freqColour (xToFreq (plot.getX() + plot.getWidth() * (float) t)).withAlpha (alpha));
    }
    return cg;
}

// Named regions of the sound above the graph; the one under the mouse (or the dragged band) lights up.
void EQDisplay::drawZones (Graphics& g)
{
    double focusF = -1.0;
    if ((draggingNodes || draggedHandle != 0) && primary >= 0) focusF = proc.bp[(size_t) primary].freq->load();
    else if (mouseInside && plot.contains (mousePos))          focusF = xToFreq (mousePos.x);
    else if (primary >= 0)                                     focusF = proc.bp[(size_t) primary].freq->load();

    g.setFont (Font (FontOptions (11.5f, Font::bold)));
    for (const auto& z : zones())
    {
        const float x0 = jmax (plot.getX(), freqToX (z.lo)), x1 = jmin (plot.getRight(), freqToX (z.hi));
        if (x1 - x0 < 6.0f) continue;
        const bool focus = focusF >= z.lo && focusF < z.hi;
        const Colour c = freqColour (std::sqrt (z.lo * z.hi));
        auto r = Rectangle<float>::leftTopRightBottom (x0 + 1.5f, 1.0f, x1 - 1.5f, kZoneHeight - 4.0f);
        g.setColour (c.withAlpha (focus ? 0.95f : 0.13f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (focus ? kInk : c.interpolatedWith (Colours::white, 0.25f).withAlpha (0.85f));
        if (r.getWidth() > 34.0f) g.drawText (u8 (z.name), r, Justification::centred);
    }
}

// The result of the whole EQ: white light at its core, the colours of the prism around it.
void EQDisplay::drawTotalCurve (Graphics& g, float zeroY)
{
    const int cols = (int) total.size();
    if (cols < 2) return;
    Path p;
    for (int c = 0; c < cols; ++c)
    {
        const Point<float> pt (plot.getX() + plot.getWidth() * (float) c / (float) (cols - 1),
                               jlimit (plot.getY() - 20.0f, plot.getBottom() + 20.0f, gainToY (total[(size_t) c])));
        c == 0 ? p.startNewSubPath (pt) : p.lineTo (pt);
    }
    Path f (p);
    f.lineTo (plot.getRight(), zeroY);
    f.lineTo (plot.getX(), zeroY);
    f.closeSubPath();
    g.setGradientFill (prismGradient (0.20f));
    g.fillPath (f);

    const bool hot = hoveredCurve || pendingCurveGrab || draggingNodes;
    g.setGradientFill (prismGradient (hot ? 0.28f : 0.16f));
    g.strokePath (p, PathStrokeType (hot ? 12.0f : 9.0f));
    g.setGradientFill (prismGradient (1.0f));
    g.strokePath (p, PathStrokeType (3.6f));
    g.setColour (Colours::white.withAlpha (0.9f));
    g.strokePath (p, PathStrokeType (1.3f));
}

void EQDisplay::drawPiano (Graphics& g)
{
    if (! viewFlag ("showPiano")) return;
    auto a = plotArea();
    Rectangle<float> strip (a.getX(), a.getBottom() + 1.0f, a.getWidth(), kPianoHeight - 2.0f);
    Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (strip.toNearestInt());
    g.setColour (Colour (0xff0c0e12));
    g.fillRect (strip);

    const int m0 = (int) std::floor (display::freqToMidi (axis.lo)), m1 = (int) std::ceil (display::freqToMidi (axis.hi));
    for (int m = m0; m <= m1; ++m)
    {
        const float x0 = freqToX (display::midiToFreq (m - 0.5)), x1 = freqToX (display::midiToFreq (m + 0.5));
        if (x1 < strip.getX() || x0 > strip.getRight()) continue;
        auto key = Rectangle<float>::leftTopRightBottom (jmax (x0, strip.getX()), strip.getY(), jmin (x1, strip.getRight()), strip.getBottom());
        const bool black = display::isBlackKey (m);
        g.setColour (black ? Colour (0xff1b1e25) : Colour (0xffc9ced8));
        g.fillRect (key.reduced (key.getWidth() > 3.0f ? 0.5f : 0.0f, 0.0f));
        if (m % 12 == 0 && key.getWidth() > 2.0f)   // mark every C
        {
            g.setColour (kAccent);
            g.fillRect (key.withHeight (2.0f));
        }
    }
    // keys under each band's frequency
    for (int b = 0; b < kNumBands; ++b)
    {
        if (! isUsed (b)) continue;
        const double f = proc.bp[(size_t) b].freq->load();
        const int m = (int) std::lround (display::freqToMidi (f));
        const float x0 = freqToX (display::midiToFreq (m - 0.5)), x1 = freqToX (display::midiToFreq (m + 0.5));
        g.setColour (bandColour (b).withAlpha (0.85f));
        g.fillRect (Rectangle<float>::leftTopRightBottom (x0, strip.getY(), jmax (x0 + 2.0f, x1), strip.getBottom()));
    }
}

void EQDisplay::paint (Graphics& g)
{
    g.fillAll (kBg);
    computeCurves();
    drawGrid (g);
    drawZones (g);
    drawPiano (g);
    auto a = plotArea();
    g.saveState();
    g.reduceClipRegion (a.toNearestInt());

    const int mode = (int) proc.analyzerMode->load();
    if (mode == 1 || mode == 3) drawSpectrum (g, pre, Colour (0xff9a97b0), false);
    if (mode == 2 || mode == 3) drawSpectrum (g, post, kAccent, true);
    const bool showSide = mode != 0 && proc.sidechainConnected.load() && stateInt ("anaSide", 1) != 0;
    if (showSide)
    {
        drawSpectrum (g, side, Colour (0xffff9f43), false);
        g.setColour (Colour (0xffff9f43));
        g.setFont (Font (FontOptions (11.0f, Font::bold)));
        g.drawText ("Sidechain", Rectangle<float> (a.getRight() - 90.0f, a.getY() + 22.0f, 82.0f, 14.0f), Justification::centredRight);
    }
    if (isFrozen() && mode != 0)
    {
        g.setColour (kAccent);
        g.setFont (Font (FontOptions (11.0f, Font::bold)));
        g.drawText (u8 ("SPECTRE GELÉ"), Rectangle<float> (a.getX() + 8.0f, a.getY() + 22.0f, 140.0f, 14.0f), Justification::centredLeft);
    }

    drawTracksBack (g);

    const float zeroY = gainToY (0.0);
    const int cols = (int) colFreq.size();
    auto colX = [&] (int c) { return a.getX() + a.getWidth() * (float) c / (float) (cols - 1); };
    auto clampY = [&] (float db) { return jlimit (a.getY() - 20.0f, a.getBottom() + 20.0f, gainToY (db)); };

    // individual bands
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& v = bandCurve[(size_t) b];
        if (v.empty()) continue;
        const bool on = proc.bp[(size_t) b].on->load() > 0.5f;
        const bool focus = selected[(size_t) b] || b == hovered;
        Path p;
        p.startNewSubPath (colX (0), clampY (v[0]));
        for (int c = 1; c < cols; ++c) p.lineTo (colX (c), clampY (v[(size_t) c]));
        const Colour col = on ? bandColour (b) : Colour (0xff6b7280);

        if (focus)
        {
            Path f (p);
            f.lineTo (colX (cols - 1), zeroY);
            f.lineTo (colX (0), zeroY);
            f.closeSubPath();
            g.setColour (col.withAlpha (0.18f));
            g.fillPath (f);
        }

        // dynamic band with a manual detector filter: show what the detector listens to (orange dots)
        const auto& bpar = proc.bp[(size_t) b];
        if (focus && on && bpar.dynOn->load() > 0.5f && bpar.scAuto->load() < 0.5f && ! proc.listensToEverything (b))
        {
            const double sr = proc.currentSampleRate.load();
            const auto det = eq::design (eq::BandPass, bpar.scFreq->load(), 0.0, bpar.scQ->load(), eq::kSlope12, sr);
            Path dp;
            for (int c = 0; c < cols; ++c)
            {
                const float y = clampY ((float) eq::magnitudeDb (det, jmin (colFreq[(size_t) c], sr * 0.49), sr));
                c == 0 ? dp.startNewSubPath (colX (c), y) : dp.lineTo (colX (c), y);
            }
            Path dots;
            const float pattern[] = { 2.0f, 3.0f };
            PathStrokeType (1.4f).createDashedStroke (dots, dp, pattern, 2);
            g.setColour (Colour (0xffff9f43).withAlpha (0.9f));
            g.fillPath (dots);
            g.setFont (Font (FontOptions (10.5f)));
            g.drawText (u8 ("détecteur"), Rectangle<float> (freqToX (bpar.scFreq->load()) - 40.0f, zeroY - 16.0f, 80.0f, 12.0f), Justification::centred);
        }

        // dynamic band: show the full range it can reach (static curve -> curve at gain + range)
        if (focus && on && bpar.dynOn->load() > 0.5f && eq::hasGain ((int) bpar.type->load()) && std::abs (bpar.dyn->load()) > 0.05f)
        {
            const double sr = proc.currentSampleRate.load();
            const float sc = proc.gainScale->load() * 0.01f;
            const auto ext = eq::design ((int) bpar.type->load(), bpar.freq->load(), (bpar.gain->load() + bpar.dyn->load()) * sc,
                                         bpar.q->load(), eq::Slope (bpar.slope->load()), sr);
            const auto stat = eq::design ((int) bpar.type->load(), bpar.freq->load(), bpar.gain->load() * sc,
                                          bpar.q->load(), eq::Slope (bpar.slope->load()), sr);
            const bool analog = proc.getActivePhaseMode() != 0;
            auto mag = [&] (const eq::Cascade& cas, const eq::AnalogCurve& curve, double f)
            {
                f = jmin (f, sr * 0.49);
                return (float) (analog ? curve.db (f)
                                       : eq::magnitudeDb (cas, f, sr));
            };
            auto analogOf = [&] (double gainDb) { return eq::AnalogCurve ((int) bpar.type->load(), bpar.freq->load(), gainDb, bpar.q->load(), eq::Slope (bpar.slope->load())); };
            const auto gExt = analogOf ((bpar.gain->load() + bpar.dyn->load()) * sc), gStat = analogOf (bpar.gain->load() * sc);
            Path extP, zone;
            for (int c = 0; c < cols; ++c)
            {
                const float ye = clampY (mag (ext, gExt, colFreq[(size_t) c]));
                c == 0 ? extP.startNewSubPath (colX (c), ye) : extP.lineTo (colX (c), ye);
            }
            zone = extP;
            for (int c = cols - 1; c >= 0; --c)
                zone.lineTo (colX (c), clampY (mag (stat, gStat, colFreq[(size_t) c])));
            zone.closeSubPath();
            g.setColour (col.withAlpha (0.12f));
            g.fillPath (zone);
            Path dashed;
            const float dashes[] = { 4.0f, 4.0f };
            PathStrokeType (1.2f).createDashedStroke (dashed, extP, dashes, 2);
            g.setColour (col.withAlpha (0.8f));
            g.fillPath (dashed);
        }
        g.setColour (col.withAlpha (focus ? 0.95f : 0.4f));
        g.strokePath (p, PathStrokeType (focus ? 1.8f : 1.0f));
    }

    drawTotalCurve (g, zeroY);

    // spectral dynamics: the correction applied right now, frequency by frequency (coral)
    if (proc.isSpectralActive())
    {
        using SD = eq::SpectralDynamics;
        Path line;
        float strongest = 0.0f;
        for (int i = 0; i < SD::displayPoints; ++i)
        {
            const float db = proc.spectral.displayGainDb[(size_t) i].load();
            strongest = jmax (strongest, std::abs (db));
            const Point<float> pt (freqToX (SD::displayFreq (i)), jlimit (a.getY(), a.getBottom(), gainToY (db)));
            i == 0 ? line.startNewSubPath (pt) : line.lineTo (pt);
        }
        if (strongest > 0.05f)
        {
            Path fill (line);
            fill.lineTo (freqToX (SD::displayFreq (SD::displayPoints - 1)), zeroY);
            fill.lineTo (freqToX (SD::displayFreq (0)), zeroY);
            fill.closeSubPath();
            const Colour coral (0xffff6b8b);
            g.setColour (coral.withAlpha (0.25f));
            g.fillPath (fill);
            g.setColour (coral.withAlpha (0.95f));
            g.strokePath (line, PathStrokeType (1.6f));
        }
    }

    // nodes
    static const char* stereoTag[] = { "", "L", "R", "M", "S" };
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& p = proc.bp[(size_t) b];
        if (p.used->load() < 0.5f) continue;
        const auto pos = nodePos (b);
        const bool on = p.on->load() > 0.5f;
        const Colour col = on ? bandColour (b) : Colour (0xff6b7280);
        const bool isSel = selected[(size_t) b];
        const float r = 8.5f + 3.0f * nodeGrow[(size_t) b];

        // halo: breathes with the sound at this frequency
        if (on)
        {
            const float hr = r + 5.0f + 16.0f * nodeEnergy[(size_t) b] + 4.0f * nodeGrow[(size_t) b];
            ColourGradient halo (col.withAlpha (0.25f + 0.40f * nodeEnergy[(size_t) b]), pos.x, pos.y, col.withAlpha (0.0f), pos.x + hr, pos.y, true);
            g.setGradientFill (halo);
            g.fillEllipse (pos.x - hr, pos.y - hr, hr * 2.0f, hr * 2.0f);
        }
        if (const float pulse = nodePulse[(size_t) b]; pulse > 0.0f)
        {
            const float pr = r + 34.0f * (1.0f - pulse);
            g.setColour (col.withAlpha (pulse * 0.8f));
            g.drawEllipse (pos.x - pr, pos.y - pr, pr * 2.0f, pr * 2.0f, 2.5f * pulse);
        }
        if (b == primary && hasWidthHandles (b) && ! sketchMode)
        {
            for (int dir : { -1, 1 })
            {
                const auto h = handlePos (b, dir);
                const bool hot = hoveredHandle == dir || draggedHandle == dir;
                Rectangle<float> grip (h.x - (hot ? 3.5f : 2.5f), h.y - (hot ? 10.0f : 8.0f), hot ? 7.0f : 5.0f, hot ? 20.0f : 16.0f);
                g.setColour (kInk);
                g.fillRoundedRectangle (grip.expanded (2.0f), 5.0f);
                g.setColour (hot ? Colours::white : col);
                g.fillRoundedRectangle (grip, 3.5f);
            }
        }

        const float dyn = proc.dynGainDb[(size_t) b].load();
        if (std::abs (dyn) > 0.05f && eq::hasGain ((int) p.type->load()))
        {
            const float y2 = jlimit (a.getY(), a.getBottom(), gainToY (p.gain->load() * proc.gainScale->load() * 0.01f + dyn));
            g.setColour (col.withAlpha (0.8f));
            g.drawLine (pos.x, pos.y, pos.x, y2, 3.0f);
        }

        if (on)
        {
            g.setColour (col);
            g.fillEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f);
        }
        else
        {
            // switched-off band: hollow node
            g.setColour (kPlot);
            g.fillEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f);
            g.setColour (col);
            g.drawEllipse (pos.x - r + 1.0f, pos.y - r + 1.0f, r * 2.0f - 2.0f, r * 2.0f - 2.0f, 1.5f);
        }
        if (isSel)
        {
            g.setColour (b == primary ? Colours::white : Colours::white.withAlpha (0.55f));
            g.drawEllipse (pos.x - r - 2.5f, pos.y - r - 2.5f, (r + 2.5f) * 2.0f, (r + 2.5f) * 2.0f, 1.5f);
        }
        g.setColour (on ? kInk : col);
        g.setFont (Font (FontOptions (12.0f, Font::bold)));
        g.drawText (String (b + 1), Rectangle<float> (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f), Justification::centred);

        const int stereoMode = (int) p.stereo->load();
        if (stereoMode > 0)
        {
            g.setColour (col);
            g.setFont (Font (FontOptions (10.0f, Font::bold)));
            g.drawText (stereoTag[stereoMode], Rectangle<float> (pos.x + r, pos.y - r - 10.0f, 12.0f, 12.0f), Justification::centred);
        }
    }

    if (! draggingNodes && ! lassoActive && ! sketchMode) drawPeaks (g);
    drawDynamicTrace (g);
    drawTracksFront (g);
    drawDynamicHelp (g);
    drawSketch (g);
    drawMatchProposal (g);

    if (lassoActive)
    {
        g.setColour (kAccent.withAlpha (0.12f));
        g.fillRect (lasso);
        g.setColour (kAccent.withAlpha (0.7f));
        g.drawRect (lasso, 1.0f);
    }

    // solo banner
    const int sb = proc.soloBand.load();
    if (sb >= 0 && sb < kNumBands && isUsed (sb))
    {
        const auto pos = nodePos (sb);
        g.setColour (Colour (0xffe0b341));
        g.drawEllipse (pos.x - 14.0f, pos.y - 14.0f, 28.0f, 28.0f, 2.0f);
        Rectangle<float> banner (a.getCentreX() - 120.0f, a.getY() + 6.0f, 240.0f, 20.0f);
        g.fillRoundedRectangle (banner, 4.0f);
        g.setColour (kInk);
        g.setFont (Font (FontOptions (12.0f, Font::bold)));
        g.drawText (u8 ("SOLO bande ") + String (sb + 1) + u8 (" — cliquez Solo pour arrêter"), banner, Justification::centred);
    }

    // the curve can be grabbed here: ghost of the band that would be created
    if (hoveredCurve && mouseInside && ! draggingNodes && ! lassoActive)
    {
        const Point<float> pt (mousePos.x, curveY (total, mousePos.x));
        const Colour c = freqColour (xToFreq (mousePos.x));
        g.setColour (c.withAlpha (0.25f));
        g.fillEllipse (pt.x - 14.0f, pt.y - 14.0f, 28.0f, 28.0f);
        g.setColour (c);
        g.fillEllipse (pt.x - 8.0f, pt.y - 8.0f, 16.0f, 16.0f);
        Path arrows;
        for (float d : { -1.0f, 1.0f })
            arrows.addTriangle (pt.x - 5.0f, pt.y + d * 19.0f, pt.x + 5.0f, pt.y + d * 19.0f, pt.x, pt.y + d * 25.0f);
        g.setColour (Colours::white.withAlpha (0.9f));
        g.fillPath (arrows);
        g.setColour (kInk);
        g.fillRect (Rectangle<float> (pt.x - 4.0f, pt.y - 1.0f, 8.0f, 2.0f));
        g.fillRect (Rectangle<float> (pt.x - 1.0f, pt.y - 4.0f, 2.0f, 8.0f));
    }

    const int info = draggingNodes || draggedHandle != 0 ? primary : hovered;
    if (info >= 0) drawReadout (g, info);
    drawCursorInfo (g);

    if (isZoomed())
    {
        g.setFont (Font (FontOptions (11.0f)));
        g.setColour (kAccent.withAlpha (0.8f));
        g.drawText (u8 ("Zoom ") + fmtFreq (axis.lo) + u8 (" – ") + fmtFreq (axis.hi) + u8 ("  (clic droit pour réinitialiser)"),
                    Rectangle<float> (a.getRight() - 360.0f, a.getY() + 4.0f, 352.0f, 16.0f), Justification::centredRight);
    }

    bool any = false;
    for (auto& p : proc.bp) any = any || p.used->load() > 0.5f;
    if (! any && ! sketchMode && ! matchPanel.isVisible() && ! tracksPanel.isVisible())
    {
        auto t = Rectangle<float> (a.getCentreX() - 260.0f, zeroY - 96.0f, 520.0f, 60.0f);
        g.setColour (Colours::white);
        g.setFont (Font (FontOptions (22.0f, Font::bold)));
        g.drawText (u8 ("Attrapez la ligne et tirez"), t.removeFromTop (30.0f), Justification::centred);
        g.setColour (kText);
        g.setFont (Font (FontOptions (14.0f)));
        g.drawText (u8 ("vers le haut pour renforcer, vers le bas pour adoucir"), t, Justification::centred);
    }
    drawHint (g);
    g.restoreState();
}
