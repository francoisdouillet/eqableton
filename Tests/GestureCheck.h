#pragma once

// Mouse gestures of the graph, checked with a simulated mouse on an editor that never reaches the
// screen (no window, nothing steals the focus). Run with: PrismEQSnapshot gestures [folder for pictures]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>

namespace gestures
{
inline EQDisplay* findDisplay (juce::Component& c)
{
    if (auto* d = dynamic_cast<EQDisplay*> (&c)) return d;
    for (auto* child : c.getChildren())
        if (auto* d = findDisplay (*child)) return d;
    return nullptr;
}

struct Mouse
{
    EQDisplay& d;
    juce::Point<float> downPos {};
    bool dragged = false;

    juce::MouseEvent event (juce::Point<float> p, int mods, int clicks = 1)
    {
        const auto now = juce::Time::getCurrentTime();
        return { juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys (mods), 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                 &d, &d, now, downPos, now, clicks, dragged };
    }
    void move (juce::Point<float> p)            { downPos = p; dragged = false; d.mouseMove (event (p, 0)); }
    void down (juce::Point<float> p, int n = 1) { downPos = p; dragged = false; d.mouseDown (event (p, juce::ModifierKeys::leftButtonModifier, n)); }
    void drag (juce::Point<float> p)            { dragged = true; d.mouseDrag (event (p, juce::ModifierKeys::leftButtonModifier)); }
    void up (juce::Point<float> p)              { d.mouseUp (event (p, juce::ModifierKeys::leftButtonModifier)); }
    void wheel (juce::Point<float> p, float delta, int mods)
    {
        juce::MouseWheelDetails w {};
        w.deltaY = delta;
        d.mouseWheelMove (event (p, mods), w);
    }
    void doubleClick (juce::Point<float> p)     { d.mouseDoubleClick (event (p, juce::ModifierKeys::leftButtonModifier, 2)); }
};

inline int run (const juce::File& pictures)
{
    PrismEQProcessor proc;
    proc.setRateAndBufferSizeDetails (48000.0, 512);
    proc.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setVisible (true);
    auto* d = findDisplay (*ed);
    if (d == nullptr) { std::cout << "display not found" << std::endl; return 1; }
    Mouse m { *d };

    int fails = 0;
    auto check = [&] (const char* name, bool ok, const juce::String& detail = {})
    {
        std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name << (detail.isNotEmpty() ? "  ->  " + detail : juce::String()) << std::endl;
        fails += ok ? 0 : 1;
    };
    auto frames = [] (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); };
    auto picture = [&] (const char* name)
    {
        frames (250);
        if (pictures == juce::File()) return;
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true, juce::SoftwareImageType());
        { juce::Graphics g (img); ed->paintEntireComponent (g, true); }
        pictures.createDirectory();
        auto f = pictures.getChildFile (juce::String (name) + ".png");
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (img, out);
    };
    auto count = [&] { int n = 0; for (auto& b : proc.bp) n += b.used->load() > 0.5f ? 1 : 0; return n; };
    auto paint = [&]   // the curve that can be grabbed is the one last drawn
    {
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true, juce::SoftwareImageType());
        juce::Graphics g (img);
        ed->paintEntireComponent (g, true);
    };

    std::cout << "== Gestes sur le graphique (souris simulee, hors ecran) ==" << std::endl;
    paint();
    const float zeroY = d->testGainToY (0.0), px3dB = zeroY - d->testGainToY (3.0);
    const juce::Point<float> at (d->testFreqToX (300.0), zeroY);
    picture ("1-vide");

    m.move (at);
    picture ("2-survol-courbe");
    m.down (at); m.up (at);
    check ("Simple clic sur la courbe : rien n'est cree", count() == 0, juce::String (count()));

    m.down (at);
    m.drag (at.translated (0, -px3dB * 0.5f));
    m.drag (at.translated (0, -px3dB * 2.0f));
    picture ("3-tirer-courbe");
    m.up (at.translated (0, -px3dB * 2.0f));
    check ("Tirer la courbe : une seule bande, sous la souris, selectionnee",
           count() == 1 && std::abs (proc.bp[0].freq->load() - 300.0f) < 3.0f && d->getSelected() == 0, juce::String (proc.bp[0].freq->load(), 1) + " Hz");
    check ("... et le gain suit la main (+6 dB)", std::abs (proc.bp[0].gain->load() - 6.0f) < 0.15f, juce::String (proc.bp[0].gain->load(), 2) + " dB");

    // where another band already lifts the curve, the new band only adds what the hand adds
    paint();
    const double f2 = 420.0;
    const double before = eq::magnitudeDb (eq::design (eq::Bell, 300.0, proc.bp[0].gain->load(), 1.0, eq::kSlope12, 48000.0), f2, 48000.0);
    const juce::Point<float> on (d->testFreqToX (f2), d->testGainToY (before));
    m.move (on); m.down (on); m.drag (on.translated (0, px3dB)); m.up (on.translated (0, px3dB));
    check ("Tirer la courbe deja relevee : 2e bande de -3 dB (pas de saut)", count() == 2 && std::abs (proc.bp[1].gain->load() + 3.0f) < 0.15f,
           juce::String (proc.bp[1].gain->load(), 2) + " dB");
    d->deleteBand (1);

    // width handles
    d->selectOnly (0);
    paint();
    const float q0 = proc.bp[0].q->load();
    auto h = d->testHandle (1);
    m.move (h);
    m.down (h); m.drag (h.translated (0.5f, 0));
    check ("Poignee de largeur : aucun saut quand on la saisit", std::abs (proc.bp[0].q->load() / q0 - 1.0f) < 0.03f, juce::String (proc.bp[0].q->load(), 3));
    m.drag (h.translated (80.0f, 0));
    const float qWide = proc.bp[0].q->load();
    const float follow = d->testHandle (1).x - (h.x + 80.0f);
    picture ("4-poignee");
    m.drag (h.translated (-40.0f, 0));
    const float qNarrow = proc.bp[0].q->load();
    m.up (h);
    check ("Poignee vers l'exterieur : bande plus large ; vers l'interieur : plus etroite", qWide < q0 && qNarrow > q0,
           "Q " + juce::String (q0, 2) + " -> " + juce::String (qWide, 2) + " / " + juce::String (qNarrow, 2));
    check ("La poignee reste sous la souris", std::abs (follow) < 1.0f, juce::String (follow, 2) + " px");
    check ("La poignee ne cree pas de bande et ne change ni frequence ni gain",
           count() == 1 && std::abs (proc.bp[0].freq->load() - 300.0f) < 3.0f && std::abs (proc.bp[0].gain->load() - 6.0f) < 0.15f);

    // double-click in the empty area, button kept down and moved: one band, adjusted at once
    const juce::Point<float> free (d->testFreqToX (3000.0), d->testGainToY (-6.0));
    m.move (free);
    m.down (free); m.up (free);
    m.down (free, 2); m.doubleClick (free); m.drag (free.translated (0, -px3dB)); m.up (free.translated (0, -px3dB));
    check ("Double-clic puis glisser : une seule bande, reglee dans le meme geste", count() == 2 && std::abs (proc.bp[1].gain->load() + 3.0f) < 0.15f,
           juce::String (proc.bp[1].gain->load(), 2) + " dB");

    // double-click exactly on the curve
    paint();
    const juce::Point<float> far (d->testFreqToX (12000.0), zeroY);
    m.move (far);
    m.down (far); m.up (far); m.down (far, 2); m.doubleClick (far); m.drag (far.translated (0, 8)); m.up (far.translated (0, 8));
    check ("Double-clic sur la courbe : une seule bande", count() == 3, juce::String (count()));

    // lasso still works away from the curve
    d->selectOnly (-1);
    paint();
    const juce::Point<float> l0 (d->testFreqToX (100.0), d->testGainToY (11.0)), l1 (d->testFreqToX (5000.0), d->testGainToY (-11.0));
    m.move (l0); m.down (l0); m.drag (l1); m.up (l1);
    check ("Glisser dans le vide : selection au lasso conservee", d->numSelected() == 2 && count() == 3, juce::String (d->numSelected()));

    // Shift + wheel on a node: slope
    d->selectOnly (0);
    paint();
    const juce::Point<float> node (d->testFreqToX (proc.bp[0].freq->load()), d->testGainToY (proc.bp[0].gain->load()));
    const float qBefore = proc.bp[0].q->load();
    m.move (node);
    m.wheel (node, 0.25f, juce::ModifierKeys::shiftModifier);
    const float s1 = proc.bp[0].slope->load();
    check ("Maj+molette sur une Cloche : pente plus raide, entre deux anciens crans, Q inchange",
           s1 > 12.0f && s1 < 18.0f && proc.bp[0].q->load() == qBefore, juce::String (s1, 1) + " dB/oct");
    for (int i = 0; i < 40; ++i) m.wheel (node, 0.25f, juce::ModifierKeys::shiftModifier);
    check ("... plafonnee a 96 dB/oct (pas de Brickwall sur une Cloche)", proc.bp[0].slope->load() == 96.0f, juce::String (proc.bp[0].slope->load(), 1));
    for (int i = 0; i < 40; ++i) m.wheel (node, -0.25f, juce::ModifierKeys::shiftModifier);
    check ("... et jamais sous 12 dB/oct", proc.bp[0].slope->load() == 12.0f, juce::String (proc.bp[0].slope->load(), 1));
    for (int i = 0; i < 8; ++i) m.wheel (node, 0.25f, juce::ModifierKeys::shiftModifier);
    if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (0, "q"))) p->setValueNotifyingHost (p->convertTo0to1 (1.0f));
    picture ("5-cloche-raide");
    if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (0, "type"))) p->setValueNotifyingHost (p->convertTo0to1 ((float) eq::LowCut));
    for (int i = 0; i < 40; ++i) m.wheel (node.withY (d->testGainToY (0.0)), 0.25f, juce::ModifierKeys::shiftModifier);
    check ("Coupe-bas : Maj+molette va jusqu'a Brickwall", proc.bp[0].slope->load() == 120.0f, juce::String (proc.bp[0].slope->load(), 1));
    if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (0, "slope"))) p->setValueNotifyingHost (p->convertTo0to1 (31.5f));

    // smallest window, linear phase (one more menu): everything must still fit
    if (auto* p = proc.apvts.getParameter ("phasemode")) p->setValueNotifyingHost (1.0f);
    d->selectOnly (0);
    ed->setSize (1000, 560);
    picture ("6-petite-fenetre");

    ed.reset();
    std::cout << (fails == 0 ? "Gestes : tout est bon" : "Gestes : " + juce::String (fails) + " echec(s)") << std::endl;
    return fails == 0 ? 0 : 1;
}
} // namespace gestures
