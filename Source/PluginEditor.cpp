#include "PluginEditor.h"

using namespace juce;

namespace
{
const Colour kBg { 0xff111318 }, kPanel { 0xff1a1d24 }, kPlot { 0xff14171d }, kGrid { 0xff232731 },
             kGridStrong { 0xff343a46 }, kText { 0xffaab3c0 }, kAccent { 0xff59c2ff };
constexpr double fMin = 10.0, fMax = 30000.0;

String u8 (const char* s) { return String::fromUTF8 (s); }

String fmtFreq (double f)
{
    return f < 1000.0 ? String (f, f < 100.0 ? 1 : 0) + " Hz" : String (f / 1000.0, f < 10000.0 ? 2 : 1) + " kHz";
}
String fmtDb (double g) { return (g > 0 ? "+" : "") + String (g, 1) + " dB"; }

Colour bandColour (int b)
{
    return Colour::fromHSV (std::fmod (0.58f + (float) b * 0.618034f, 1.0f), 0.6f, 1.0f, 1.0f);
}
} // namespace

//==============================================================================
PrismLookAndFeel::PrismLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, kBg);
    setColour (Slider::textBoxTextColourId, kText);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::rotarySliderFillColourId, kAccent);
    setColour (ComboBox::backgroundColourId, Colour (0xff222630));
    setColour (ComboBox::outlineColourId, Colour (0xff333845));
    setColour (ComboBox::textColourId, kText);
    setColour (ComboBox::arrowColourId, kText);
    setColour (PopupMenu::backgroundColourId, Colour (0xff1d2028));
    setColour (PopupMenu::highlightedBackgroundColourId, kAccent.withAlpha (0.3f));
    setColour (PopupMenu::textColourId, kText);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (Label::textColourId, kText);
    setColour (TextButton::buttonColourId, Colour (0xff2a2e38));
    setColour (TextButton::textColourOffId, kText);
    setColour (ToggleButton::textColourId, kText);
    setColour (ToggleButton::tickColourId, kAccent);
    setColour (ToggleButton::tickDisabledColourId, kGridStrong);
}

void PrismLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float a0, float a1, Slider& s)
{
    auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const float arcR = radius - 3.0f;
    const bool enabled = s.isEnabled();

    Path bg;
    bg.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (Colour (0xff2a2e37));
    g.strokePath (bg, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));

    if (enabled)
    {
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float from = bipolar ? a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0) : a0;
        Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, jmin (from, ang), jmax (from, ang), true);
        g.setColour (s.findColour (Slider::rotarySliderFillColourId));
        g.strokePath (val, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const float kr = radius - 9.0f;
    g.setColour (Colour (0xff20242c));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (Colour (0xff363b47));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

    g.setColour (enabled ? Colours::white.withAlpha (0.85f) : kGridStrong);
    const Point<float> p1 = c.getPointOnCircumference (kr * 0.35f, ang), p2 = c.getPointOnCircumference (kr * 0.9f, ang);
    g.drawLine ({ p1, p2 }, 2.0f);
}

//==============================================================================
void SpectrumAnalyzer::pull (PrismEQProcessor::AnalyzerFifo& f)
{
    float tmp[2048];
    int got;
    while ((got = f.pull (tmp, 2048)) > 0)
    {
        for (int i = 0; i < got; ++i)
        {
            ring[(size_t) writePos] = tmp[i];
            writePos = (writePos + 1) & (size - 1);
        }
        newSamples += got;
    }
}

void SpectrumAnalyzer::compute (double sr)
{
    if (newSamples == 0)
    {
        for (auto& d : db) d = jmax (-120.0f, d - 1.5f);
        return;
    }
    newSamples = 0;

    for (int i = 0; i < size; ++i)
        fftData[(size_t) i] = ring[(size_t) ((writePos + i) & (size - 1))];
    std::fill (fftData.begin() + size, fftData.end(), 0.0f);

    window.multiplyWithWindowingTable (fftData.data(), (size_t) size);
    fft.performFrequencyOnlyForwardTransform (fftData.data());

    const float norm = 2.0f / (float) size;
    for (int k = 1; k <= size / 2; ++k)
    {
        const double f = k * sr / size;
        const float level = 20.0f * std::log10 (jmax (fftData[(size_t) k] * norm, 1e-9f))
                          + 4.5f * (float) std::log2 (f / 1000.0);   // pink-noise tilt
        auto& d = db[(size_t) k];
        d = level > d ? d * 0.4f + level * 0.6f : d * 0.85f + level * 0.15f;
    }
}

//==============================================================================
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

//==============================================================================
BandPanel::BandPanel (PrismEQProcessor& p) : proc (p)
{
    title.setFont (Font (FontOptions (15.0f, Font::bold)));
    addAndMakeVisible (title);

    onBtn.setButtonText ("On");
    addAndMakeVisible (onBtn);
    delBtn.setButtonText ("Supprimer");
    delBtn.onClick = [this] { if (onDelete) onDelete(); };
    addAndMakeVisible (delBtn);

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
    for (Component* c : std::initializer_list<Component*> { &onBtn, &delBtn, &typeBox, &slopeBox, &stereoBox, &freq, &gain, &q, &dyn, &thr })
        c->setEnabled (has);

    if (! has)
    {
        title.setText (u8 ("Aucune bande sélectionnée"), dontSendNotification);
        repaint();
        return;
    }

    title.setText ("Bande " + String (b + 1), dontSendNotification);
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
        g.drawText (u8 ("Double-clic : créer  •  Glisser : fréquence/gain  •  Maj : réglage fin  •  Molette : Q  •  Clic droit : options  •  Alt+clic / Suppr : effacer"),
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
    onBtn.setBounds (row.removeFromLeft (60));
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

//==============================================================================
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

    for (auto* s : { &outSlider, &scaleSlider })
    {
        s->setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
        s->setTextBoxStyle (Slider::TextBoxBelow, false, 80, 18);
        addAndMakeVisible (*s);
    }
    outSlider.setDoubleClickReturnValue (true, 0.0);
    scaleSlider.setDoubleClickReturnValue (true, 100.0);
    outLabel.setText ("Sortie", dontSendNotification);
    scaleLabel.setText (u8 ("Échelle gain"), dontSendNotification);
    for (auto* l : { &outLabel, &scaleLabel }) { l->setJustificationType (Justification::centred); l->setFont (Font (FontOptions (12.0f))); addAndMakeVisible (*l); }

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

    auto bottom = r.removeFromBottom (150).reduced (10, 8);
    auto globals = bottom.removeFromRight (200);
    bottom.removeFromRight (8);
    panel.setBounds (bottom);

    globals = globals.reduced (6, 4);
    auto g1 = globals.removeFromLeft (globals.getWidth() / 2);
    scaleLabel.setBounds (g1.removeFromTop (16));
    scaleSlider.setBounds (g1);
    outLabel.setBounds (globals.removeFromTop (16));
    outSlider.setBounds (globals);

    display.setBounds (r.reduced (10, 0));
}
