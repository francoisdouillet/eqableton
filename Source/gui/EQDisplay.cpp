#include "EQDisplay.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

EQDisplay::EQDisplay (PrismEQProcessor& p) : proc (p)
{
    setWantsKeyboardFocus (true);
    proc.analyzerActive.store (true);
    startTimerHz (30);
}

EQDisplay::~EQDisplay()
{
    proc.analyzerActive.store (false);
}

Rectangle<float> EQDisplay::plotArea() const
{
    return getLocalBounds().toFloat().withTrimmedBottom (18.0f).withTrimmedRight (38.0f).withTrimmedLeft (2.0f).withTrimmedTop (2.0f);
}

float EQDisplay::freqToX (double f) const
{
    auto a = plotArea();
    return a.getX() + a.getWidth() * (float) (std::log (f / fMin) / std::log (fMax / fMin));
}

double EQDisplay::xToFreq (float x) const
{
    auto a = plotArea();
    return fMin * std::pow (fMax / fMin, (double) ((x - a.getX()) / a.getWidth()));
}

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
    return jlimit (a.getY(), a.getBottom(), jmap (db, -90.0f, 12.0f, a.getBottom(), a.getY()));
}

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
        if (proc.bp[(size_t) b].used->load() < 0.5f) continue;
        const float d = nodePos (b).getDistanceFrom (pos);
        if (d < bestD || (d <= 11.0f && b == selected)) { bestD = d; best = b; }
    }
    return best;
}

void EQDisplay::setParam (int b, const char* name, float v)
{
    if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (b, name)))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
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

void EQDisplay::setSelected (int b)
{
    if (b == selected) return;
    selected = b;
    if (onSelectionChanged) onSelectionChanged (b);
    repaint();
}

int EQDisplay::createBand (double f, double g)
{
    for (int b = 0; b < kNumBands; ++b)
    {
        if (proc.bp[(size_t) b].used->load() > 0.5f) continue;

        int type = eq::Bell;
        if (f < 25.0)        { type = eq::LowCut;  g = 0.0; }
        else if (f > 18000.0) { type = eq::HighCut; g = 0.0; }

        const float sc = proc.gainScale->load() * 0.01f;
        setParam (b, "type", (float) type);
        setParam (b, "freq", (float) jlimit (fMin, fMax, f));
        setParam (b, "gain", (float) jlimit (-30.0, 30.0, sc > 0.001f ? g / sc : 0.0));
        setParam (b, "q", eq::isCut (type) ? 0.7071f : 1.0f);
        setParam (b, "slope", 1.0f);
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
    setParam (b, "used", 0.0f);
    if (selected == b) setSelected (-1);
    if (hovered == b) hovered = -1;
    repaint();
}

void EQDisplay::showBandMenu (int b)
{
    const auto& p = proc.bp[(size_t) b];
    const int type = (int) p.type->load(), slope = (int) p.slope->load(), mode = (int) p.stereo->load();

    PopupMenu m, types, slopes, st;
    for (int i = 0; i < PrismEQProcessor::typeNames().size(); ++i)   types.addItem (100 + i, PrismEQProcessor::typeNames()[i], true, i == type);
    for (int i = 0; i < PrismEQProcessor::slopeNames().size(); ++i)  slopes.addItem (200 + i, PrismEQProcessor::slopeNames()[i], true, i == slope);
    for (int i = 0; i < PrismEQProcessor::stereoNames().size(); ++i) st.addItem (300 + i, PrismEQProcessor::stereoNames()[i], true, i == mode);

    m.addSectionHeader ("Bande " + String (b + 1));
    m.addSubMenu ("Type", types);
    m.addSubMenu ("Pente", slopes, eq::isCut (type));
    m.addSubMenu (u8 ("Placement stéréo"), st);
    m.addSeparator();
    m.addItem (1, p.on->load() > 0.5f ? u8 ("Désactiver (bypass)") : u8 ("Activer"));
    m.addItem (2, "Supprimer");

    Component::SafePointer<EQDisplay> safe (this);
    m.showMenuAsync (PopupMenu::Options(), [safe, b] (int r)
    {
        if (safe == nullptr || r == 0) return;
        auto& self = *safe;
        if (r >= 300)      self.setParam (b, "stereo", (float) (r - 300));
        else if (r >= 200) self.setParam (b, "slope", (float) (r - 200));
        else if (r >= 100) self.setParam (b, "type", (float) (r - 100));
        else if (r == 1)   self.setParam (b, "on", self.proc.bp[(size_t) b].on->load() > 0.5f ? 0.0f : 1.0f);
        else if (r == 2)   self.deleteBand (b);
        self.repaint();
    });
}

void EQDisplay::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    const int hit = hitNode (e.position);

    if (e.mods.isPopupMenu())
    {
        if (hit >= 0) { setSelected (hit); showBandMenu (hit); }
        return;
    }
    if (hit < 0) { setSelected (-1); return; }

    if (e.mods.isAltDown()) { deleteBand (hit); return; }

    setSelected (hit);
    dragging = hit;
    const auto& p = proc.bp[(size_t) hit];
    startFreq = p.freq->load();
    startGain = p.gain->load();
    startQ    = p.q->load();
    gesture (hit, true);
}

void EQDisplay::mouseDrag (const MouseEvent& e)
{
    if (dragging < 0) return;
    const float fine = e.mods.isShiftDown() ? 0.15f : 1.0f;
    const auto d = (e.position - e.mouseDownPosition) * fine;
    const int b = dragging;
    const int type = (int) proc.bp[(size_t) b].type->load();

    auto set = [this, b] (const char* n, float v)
    {
        if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (b, n)))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    };

    set ("freq", (float) jlimit (fMin, fMax, xToFreq (freqToX (startFreq) + d.x)));

    if (eq::hasGain (type))
    {
        const float sc = proc.gainScale->load() * 0.01f;
        const double disp = yToGain (gainToY (startGain * sc) + d.y);
        set ("gain", (float) jlimit (-30.0, 30.0, sc > 0.001f ? disp / sc : (double) startGain));
    }
    else
    {
        set ("q", (float) jlimit (0.025, 40.0, startQ * std::pow (2.0, -d.y / 40.0)));
    }
    repaint();
}

void EQDisplay::mouseUp (const MouseEvent&)
{
    if (dragging >= 0) gesture (dragging, false);
    dragging = -1;
}

void EQDisplay::mouseMove (const MouseEvent& e)
{
    const int h = hitNode (e.position);
    if (h != hovered) { hovered = h; repaint(); }
    setMouseCursor (h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void EQDisplay::mouseExit (const MouseEvent&)
{
    hovered = -1;
    repaint();
}

void EQDisplay::mouseDoubleClick (const MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    const int hit = hitNode (e.position);
    if (hit >= 0) { deleteBand (hit); return; }
    if (! plotArea().contains (e.position)) return;

    const int b = createBand (xToFreq (e.position.x), yToGain (e.position.y));
    if (b >= 0) setSelected (b);
}

void EQDisplay::mouseWheelMove (const MouseEvent&, const MouseWheelDetails& w)
{
    const int b = hovered >= 0 ? hovered : selected;
    if (b < 0) return;
    const float q = proc.bp[(size_t) b].q->load();
    const float delta = w.deltaY != 0.0f ? w.deltaY : w.deltaX;
    setParam (b, "q", jlimit (0.025f, 40.0f, q * std::pow (2.0f, delta * 1.5f)));
    repaint();
}

bool EQDisplay::keyPressed (const KeyPress& k)
{
    if ((k == KeyPress::deleteKey || k == KeyPress::backspaceKey) && selected >= 0)
    {
        deleteBand (selected);
        return true;
    }
    return false;
}

void EQDisplay::timerCallback()
{
    const int mode = (int) proc.analyzerMode->load();
    proc.analyzerActive.store (mode != 0);
    const double sr = proc.currentSampleRate.load();
    pre.pull (proc.preFifo);
    post.pull (proc.postFifo);
    if (mode == 1 || mode == 3) pre.compute (sr);
    if (mode == 2 || mode == 3) post.compute (sr);

    if (selected >= 0 && proc.bp[(size_t) selected].used->load() < 0.5f)
        setSelected (-1);
    repaint();
}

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
        const auto cas = eq::design (type, p.freq->load(), g, p.q->load(), (int) p.slope->load(), sr);
        const bool on = p.on->load() > 0.5f;

        v.resize ((size_t) cols);
        for (int c = 0; c < cols; ++c)
        {
            v[(size_t) c] = colFreq[(size_t) c] < sr * 0.5 ? (float) eq::magnitudeDb (cas, colFreq[(size_t) c], sr) : v[(size_t) jmax (0, c - 1)];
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
    for (double dec = 10.0; dec <= 10000.0; dec *= 10.0)
        for (int m = 1; m <= 9; ++m)
        {
            const double f = dec * m;
            if (f < fMin || f > fMax) continue;
            const float x = freqToX (f);
            g.setColour (m == 1 ? kGridStrong : kGrid);
            g.drawVerticalLine (roundToInt (x), a.getY(), a.getBottom());
        }
    for (double f : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0 })
    {
        const float x = freqToX (f);
        g.setColour (kText.withAlpha (0.7f));
        const String s = f >= 1000.0 ? String ((int) (f / 1000.0)) + "k" : String ((int) f);
        g.drawText (s, Rectangle<float> (x - 20.0f, a.getBottom() + 2.0f, 40.0f, 14.0f), Justification::centred);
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

void EQDisplay::drawSpectrum (Graphics& g, const SpectrumAnalyzer& an, Colour c)
{
    auto a = plotArea();
    const double sr = proc.currentSampleRate.load();
    constexpr int N = SpectrumAnalyzer::size;
    Path p;
    bool started = false;

    for (float x = a.getX(); x <= a.getRight(); x += 1.5f)
    {
        const double b0 = jlimit (1.0, (double) (N / 2), xToFreq (x) * N / sr);
        const double b1 = jlimit (1.0, (double) (N / 2), xToFreq (x + 1.5f) * N / sr);
        float m;
        if (b1 - b0 < 1.0)
        {
            const int i = (int) b0;
            const float fr = (float) (b0 - i);
            m = an.db[(size_t) i] * (1.0f - fr) + an.db[(size_t) jmin (i + 1, N / 2)] * fr;
        }
        else
        {
            m = -120.0f;
            for (int k = (int) b0; k <= (int) b1; ++k) m = jmax (m, an.db[(size_t) k]);
        }
        const float y = specToY (m);
        if (! started) { p.startNewSubPath (x, y); started = true; }
        else p.lineTo (x, y);
    }
    if (! started) return;

    Path fill (p);
    fill.lineTo (a.getRight(), a.getBottom());
    fill.lineTo (a.getX(), a.getBottom());
    fill.closeSubPath();
    g.setColour (c.withAlpha (0.16f));
    g.fillPath (fill);
    g.setColour (c.withAlpha (0.5f));
    g.strokePath (p, PathStrokeType (1.0f));
}

void EQDisplay::drawReadout (Graphics& g, int b)
{
    const auto& p = proc.bp[(size_t) b];
    const int type = (int) p.type->load();
    String s = fmtFreq (p.freq->load());
    if (eq::hasGain (type)) s << "   " << fmtDb (p.gain->load());
    s << "   Q " << String (p.q->load(), 2);
    const float dyn = proc.dynGainDb[(size_t) b].load();
    if (std::abs (dyn) > 0.05f) s << "   dyn " << fmtDb (dyn);

    auto pos = nodePos (b);
    g.setFont (Font (FontOptions (12.0f)));
    const float w = 24.0f + (float) s.length() * 6.6f;
    Rectangle<float> box (pos.x - w * 0.5f, pos.y - 38.0f, w, 20.0f);
    if (box.getY() < plotArea().getY()) box.setY (pos.y + 16.0f);
    box = box.constrainedWithin (plotArea());
    g.setColour (Colour (0xe0101216));
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (bandColour (b));
    g.drawRoundedRectangle (box, 4.0f, 1.0f);
    g.setColour (Colours::white);
    g.drawText (s, box, Justification::centred);
}

void EQDisplay::paint (Graphics& g)
{
    g.fillAll (kBg);
    drawGrid (g);
    auto a = plotArea();
    g.saveState();
    g.reduceClipRegion (a.toNearestInt());

    const int mode = (int) proc.analyzerMode->load();
    if (mode == 1 || mode == 3) drawSpectrum (g, pre, Colour (0xff8a93a3));
    if (mode == 2 || mode == 3) drawSpectrum (g, post, kAccent);

    computeCurves();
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
        const bool focus = b == selected || b == hovered;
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
        g.setColour (col.withAlpha (focus ? 0.9f : 0.35f));
        g.strokePath (p, PathStrokeType (focus ? 1.6f : 1.0f));
    }

    // summed curve
    {
        Path p;
        p.startNewSubPath (colX (0), clampY (total[0]));
        for (int c = 1; c < cols; ++c) p.lineTo (colX (c), clampY (total[(size_t) c]));
        Path f (p);
        f.lineTo (colX (cols - 1), zeroY);
        f.lineTo (colX (0), zeroY);
        f.closeSubPath();
        g.setColour (Colours::white.withAlpha (0.05f));
        g.fillPath (f);
        g.setColour (Colours::white.withAlpha (0.95f));
        g.strokePath (p, PathStrokeType (2.2f, PathStrokeType::curved, PathStrokeType::rounded));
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
        const float r = (b == selected || b == hovered) ? 8.5f : 7.0f;

        const float dyn = proc.dynGainDb[(size_t) b].load();
        if (std::abs (dyn) > 0.05f && eq::hasGain ((int) p.type->load()))
        {
            const float y2 = jlimit (a.getY(), a.getBottom(), gainToY (p.gain->load() * proc.gainScale->load() * 0.01f + dyn));
            g.setColour (col.withAlpha (0.8f));
            g.drawLine (pos.x, pos.y, pos.x, y2, 3.0f);
        }

        g.setColour (col.withAlpha (on ? 0.95f : 0.6f));
        g.fillEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f);
        if (b == selected)
        {
            g.setColour (Colours::white);
            g.drawEllipse (pos.x - r - 2.5f, pos.y - r - 2.5f, (r + 2.5f) * 2.0f, (r + 2.5f) * 2.0f, 1.5f);
        }
        g.setColour (Colour (0xff111318));
        g.setFont (Font (FontOptions (10.5f, Font::bold)));
        g.drawText (String (b + 1), Rectangle<float> (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f), Justification::centred);

        const int stereoMode = (int) p.stereo->load();
        if (stereoMode > 0)
        {
            g.setColour (col);
            g.setFont (Font (FontOptions (10.0f, Font::bold)));
            g.drawText (stereoTag[stereoMode], Rectangle<float> (pos.x + r, pos.y - r - 10.0f, 12.0f, 12.0f), Justification::centred);
        }
    }

    const int info = dragging >= 0 ? dragging : hovered;
    if (info >= 0) drawReadout (g, info);

    bool any = false;
    for (auto& p : proc.bp) any = any || p.used->load() > 0.5f;
    if (! any)
    {
        g.setColour (kText.withAlpha (0.6f));
        g.setFont (Font (FontOptions (15.0f)));
        g.drawText (u8 ("Double-cliquez n'importe où pour créer une bande"), a, Justification::centred);
    }
    g.restoreState();
}

