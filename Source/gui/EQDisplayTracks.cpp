// "Pistes": the other PrismEQ instances of the project and the collisions with them.
// (part of EQDisplay, kept apart because it only deals with other instances)
#include "EQDisplay.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

void EQDisplay::initTracks()
{
    tracksBtn.setButtonText ("Pistes");
    tracksBtn.setTooltip (u8 ("Voir et régler les PrismEQ des autres pistes, et repérer les fréquences qu'elles se disputent avec celle-ci"));
    tracksBtn.onClick = [this]
    {
        // list hidden but collisions still shown: a click brings everything back off
        setTracksOpen (! tracksOn);
    };
    addAndMakeVisible (tracksBtn);
    addChildComponent (tracksPanel);

    tracksPanel.onClose  = [this] { tracksPanel.setVisible (false); };
    tracksPanel.onFocus  = [this] (int id) { focusId = focusId == id ? 0 : id; updateTracks (0.0); };
    tracksPanel.onOpen   = [this] (int id) { if (onOpenInstance) onOpenInstance (id); };
    tracksPanel.onBypass = [this] (int id, bool bypassed)
    {
        if (auto* other = proc.hub->find (id))
            if (auto* p = other->apvts.getParameter ("bypass"))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (bypassed ? 1.0f : 0.0f);
                p->endChangeGesture();
            }
        updateTracks (0.0);
    };
    tracksPanel.onRename = [this] (int id, String name)
    {
        if (auto* other = proc.hub->find (id)) other->setInstanceName (name);
        updateTracks (0.0);
    };
    proc.hub->listeners.add (this);
}

void EQDisplay::releaseTracks()
{
    if (tracksOn) --proc.hub->watchers;
    tracksOn = false;
    proc.hub->listeners.remove (this);
}

void EQDisplay::setTracksOpen (bool open)
{
    if (open != tracksOn)
    {
        tracksOn = open;
        proc.hub->watchers += open ? 1 : -1;       // every instance starts / stops sharing its spectrum
        tracksBtn.setToggleState (open, dontSendNotification);
        meters.clear();
        spots.clear();
        clash.fill (0.0f);
        focusId = 0;
        hoveredSpot = -1;
    }
    tracksPanel.setVisible (open);
    if (open) updateTracks (0.0);
    repaint();
}

void EQDisplay::instanceRemoved (PrismEQProcessor&)
{
    // only ids are kept: forget the ones that are gone at once
    if (tracksOn) updateTracks (0.0);
}

void EQDisplay::updateTracks (double seconds)
{
    if (! tracksOn) return;
    using CM = eq::CollisionMeter;
    const auto entries = proc.hub->all();
    const auto mine = proc.sharedLevels();

    if (std::none_of (entries.begin(), entries.end(), [this] (const InstanceHub::Entry& e) { return e.id == focusId; })) focusId = 0;
    for (auto it = meters.begin(); it != meters.end();)
        it = std::any_of (entries.begin(), entries.end(), [&] (const InstanceHub::Entry& e) { return e.id == it->first; }) ? std::next (it) : meters.erase (it);

    std::array<float, CM::size> combined {};
    std::array<int, CM::size> culprit {};
    std::vector<InstancePanel::Row> rows;
    for (const auto& e : entries)
    {
        auto& other = *e.p;
        InstancePanel::Row row;
        row.id = e.id;
        row.name = other.getInstanceName();
        row.self = e.p == &proc;
        row.bypassed = other.bypass->load() > 0.5f;
        row.windowOpen = other.getActiveEditor() != nullptr;
        row.focused = e.id == focusId;

        // its EQ curve
        const double sr = other.currentSampleRate.load();
        const float sc = other.gainScale->load() * 0.01f;
        for (const auto& p : other.bp)
        {
            if (p.used->load() < 0.5f || p.on->load() < 0.5f) continue;
            const auto cas = eq::design ((int) p.type->load(), p.freq->load(), p.gain->load() * sc, p.q->load(), eq::Slope (p.slope->load()), sr);
            for (int i = 0; i < InstancePanel::kCurvePoints; ++i)
                row.curveDb[(size_t) i] += (float) eq::magnitudeDb (cas, jmin (sr * 0.49, 20.0 * std::pow (1000.0, i / (InstancePanel::kCurvePoints - 1.0))), sr);
        }
        for (auto& v : row.curveDb) v = std::round (v * 10.0f) * 0.1f;      // repaint the row only for visible changes

        if (! row.self)
        {
            const auto theirs = other.sharedLevels();
            row.silent = *std::max_element (theirs.begin(), theirs.end()) <= CM::silenceDb;
            auto& m = meters[e.id];
            if (seconds > 0.0) m.update (mine, theirs, seconds);
            row.collision = std::round (m.worst() * 20.0f) / 20.0f;
            row.collisionFreq = m.worstFreq();
            if (focusId == 0 || focusId == e.id)
                for (int i = 0; i < CM::size; ++i)
                    if (m.at (i) > combined[(size_t) i]) { combined[(size_t) i] = m.at (i); culprit[(size_t) i] = e.id; }
        }
        rows.push_back (row);
    }
    std::stable_partition (rows.begin(), rows.end(), [] (const InstancePanel::Row& r) { return r.self; });   // this track first
    tracksPanel.setRows (rows);
    if (tracksPanel.isVisible()) layoutTracksPanel();

    clash = combined;
    spots.clear();
    for (const auto& s : CM::spots (combined))
    {
        const int i = jlimit (0, CM::size - 1, roundToInt (std::log2 (s.freq / CM::freqAt (0)) * CM::perOctave));
        String name;
        for (const auto& r : rows) if (r.id == culprit[(size_t) i]) name = r.name;
        spots.push_back ({ s.freq, s.score, name, {} });
    }
    layoutSpots();
}

void EQDisplay::layoutTracksPanel()
{
    const int w = jmin (340, (int) plot.getWidth() - 16), h = jmin (tracksPanel.idealHeight(), (int) plot.getHeight() - 46);
    tracksPanel.setBounds ((int) plot.getRight() - w - 8, (int) plot.getY() + 8, w, h);
}

// Markers under the top of the graph; the ones that would overlap go one line lower.
void EQDisplay::layoutSpots()
{
    const Font f (FontOptions (11.5f, Font::bold));
    for (size_t i = 0; i < spots.size(); ++i)
    {
        auto& s = spots[i];
        const float w = jmin (130.0f, GlyphArrangement::getStringWidth (f, s.name) + 16.0f), x = freqToX (s.freq);
        s.box = Rectangle<float> (x - w * 0.5f, plot.getY() + 26.0f, w, 19.0f).constrainedWithin (plot);
        for (size_t tries = 0; tries < i; ++tries)
            for (size_t j = 0; j < i; ++j)
                if (spots[j].box.expanded (3.0f, 1.0f).intersects (s.box)) s.box.setY (spots[j].box.getBottom() + 3.0f);
        if (x < plot.getX() || x > plot.getRight()) s.box = {};            // outside the zoomed view
    }
}

int EQDisplay::hitSpot (Point<float> p) const
{
    for (size_t i = 0; i < spots.size(); ++i)
        if (spots[i].box.contains (p)) return (int) i;
    return -1;
}

// Behind the curves: where the tracks compete (white light), and the spectrum of the compared track.
void EQDisplay::drawTracksBack (Graphics& g)
{
    if (! tracksOn) return;
    using CM = eq::CollisionMeter;
    if (*std::max_element (clash.begin(), clash.end()) > 0.05f)
    {
        ColourGradient cg (Colours::transparentWhite, plot.getX(), 0.0f, Colours::transparentWhite, plot.getRight(), 0.0f, false);
        for (int i = 0; i < CM::size; ++i)
        {
            const double t = (freqToX (CM::freqAt (i)) - plot.getX()) / plot.getWidth();
            if (t > 0.0 && t < 1.0) cg.addColour (t, Colours::white.withAlpha (0.20f * clash[(size_t) i] * clash[(size_t) i]));
        }
        g.setGradientFill (cg);
        g.fillRect (plot);
    }

    if (auto* other = focusId != 0 ? proc.hub->find (focusId) : nullptr)
    {
        const double sr = other->currentSampleRate.load();
        Path p;
        for (float x = plot.getX(); x <= plot.getRight(); x += 3.0f)
        {
            const float y = specToY (other->shared.levelAt (jmin (xToFreq (x), sr * 0.49), sr));
            x == plot.getX() ? p.startNewSubPath (x, y) : p.lineTo (x, y);
        }
        g.setColour (Colours::white.withAlpha (0.8f));
        g.strokePath (p, PathStrokeType (1.6f));
        g.setFont (Font (FontOptions (11.5f, Font::bold)));
        g.drawText (u8 ("Trait blanc : ") + other->getInstanceName(), Rectangle<float> (plot.getX() + 8.0f, plot.getY() + 24.0f, 260.0f, 16.0f), Justification::centredLeft);
    }
}

void EQDisplay::drawTracksFront (Graphics& g)
{
    if (! tracksOn || sketchMode) return;
    for (size_t i = 0; i < spots.size(); ++i)
    {
        const auto& s = spots[i];
        if (s.box.isEmpty()) continue;
        const bool hot = (int) i == hoveredSpot;
        const float x = freqToX (s.freq), alpha = jlimit (0.6f, 1.0f, s.score + 0.2f);
        g.setColour (Colours::white.withAlpha (hot ? 0.8f : 0.35f));
        g.drawLine (x, s.box.getBottom(), x, curveY (total, x), hot ? 1.8f : 1.0f);
        g.setColour (Colours::white.withAlpha (hot ? 1.0f : alpha));
        g.fillRoundedRectangle (hot ? s.box.expanded (2.0f) : s.box, 9.0f);
        g.setColour (kInk);
        g.setFont (Font (FontOptions (11.5f, Font::bold)));
        g.drawFittedText (s.name, s.box.toNearestInt().reduced (6, 0), Justification::centred, 1, 0.8f);
    }
}

String EQDisplay::spotHint() const
{
    if (hoveredSpot < 0 || hoveredSpot >= (int) spots.size()) return {};
    const auto& s = spots[(size_t) hoveredSpot];
    return u8 ("« ") + s.name + u8 (" » et cette piste sont fortes en même temps vers ") + fmtFreq (s.freq) + u8 ("  •  Tirez vers le bas pour lui laisser la place");
}
