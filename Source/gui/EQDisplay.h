#pragma once

#include "../PluginProcessor.h"
#include "../dsp/SpectrumAnalyzer.h"
#include "DisplayMath.h"
#include "../BandClipboard.h"
#include "../dsp/EQSketch.h"
#include "../dsp/SpectrumMatch.h"
#include "MatchPanel.h"
#include "InstancePanel.h"
#include <map>

// Interactive EQ graph: spectrum, band curves, draggable band nodes.
//
// Mouse / keyboard:
//   drag the curve       create a Bell band under the mouse (the curve follows the hand)
//   drag side handles    width (Q) of the selected band
//   double-click empty   create a Bell band          double-click node   band on/off
//   drag node            frequency + gain (Q for cut/notch/pass types), Shift = fine
//   wheel on node        Q (all selected bands if the node is selected)
//   Ctrl+click node      add / remove from selection  drag on empty area  lasso selection
//   Ctrl+A / Esc         select all / clear           Delete, Alt+click   delete band(s)
//   right-click node     menu (type, slope, routing, on/off, solo, delete)
//   right-click empty    view menu (zoom reset, piano keyboard, snap to notes)
//   Ctrl+wheel           horizontal zoom around the mouse   Alt+wheel   scroll left / right
class EQDisplay : public juce::Component, private juce::Timer, private InstanceHub::Listener
{
public:
    explicit EQDisplay (PrismEQProcessor&);
    ~EQDisplay() override;

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void resized() override;

    // Primary band = the one shown in the band panel (-1 = none)
    int getSelected() const { return primary; }
    int numSelected() const;
    void selectOnly (int b);
    void deleteSelected();
    void deleteBand (int b);
    std::function<void (int)> onSelectionChanged;

    // Copy / paste bands through the system clipboard (works between instances)
    int copySelected();      // returns how many bands were copied
    int pasteBands();        // returns how many bands were pasted (free slots only)

    // EQ Sketch: draw the wanted curve, bands are created when the mouse is released
    void setSketchMode (bool on);
    bool isSketchMode() const { return sketchMode; }
    int applySketch (const std::vector<double>& targetDisplayDb);   // replaces all bands, returns how many were created
    void showSketchOverlay (const std::vector<double>& drawnDb);     // developer snapshots: show a drawing
    int applyBands (const std::vector<eq::SketchBand>& bands);       // replaces all bands with these

    // EQ Match
    void setMatchOpen (bool open);
    void setMatchProposal (const std::vector<eq::SketchBand>& bands) { matchProposal = bands; repaint(); }   // developer snapshots

    // Analyzer
    void showAnalyzerMenu();
    void setFrozen (bool f) { pre.setFrozen (f); post.setFrozen (f); repaint(); }
    bool isFrozen() const   { return post.isFrozen(); }

    // Other instances of the project: list, and collisions with this track (EQDisplayTracks.cpp)
    void setTracksOpen (bool open);
    std::function<void (int id)> onOpenInstance;                    // the user wants to adjust that instance from here
    InstancePanel& getTracksPanel() { return tracksPanel; }
    struct CollisionSpot { double freq; float score; juce::String name; juce::Rectangle<float> box; };
    const std::vector<CollisionSpot>& collisionSpots() const { return spots; }

    // geometry, for the simulated-mouse checks (Tests/GestureCheck.h)
    float testFreqToX (double f) const { return freqToX (f); }
    float testGainToY (double g) const { return gainToY (g); }
    juce::Point<float> testHandle (int dir) const { return handlePos (primary, dir); }

private:
    void timerCallback() override;
    juce::Rectangle<float> plotArea() const { return plot; }
    juce::Rectangle<float> computePlotArea() const;
    juce::Rectangle<float> plot;              // cached: read for every point drawn
    static constexpr float kZoneHeight = 20.0f;
    float freqToX (double f) const;
    double xToFreq (float x) const;
    float gainToY (double g) const;
    double yToGain (float y) const;
    float specToY (float db) const;
    double range() const;
    juce::Point<float> nodePos (int b) const;
    int hitNode (juce::Point<float>) const;
    bool isUsed (int b) const;
    int createBand (double freq, double gain);
    void setParam (int b, const char* name, float v);
    void setParamNoGesture (int b, const char* name, float v);
    void gesture (int b, bool begin);
    void setPrimary (int b);
    void showBandMenu (int b);
    void computeCurves();
    void drawGrid (juce::Graphics&);
    void drawSpectrum (juce::Graphics&, const eq::SpectrumAnalyzer&, juce::Colour, bool prism);
    void drawPeaks (juce::Graphics&);
    eq::AnalyzerSettings analyzerSettings() const;
    int stateInt (const char* name, int def) const;
    void setStateInt (const char* name, int v);
    float specTopDb() const { return 12.0f; }
    float specBottomDb() const;
    float specFloorDb() const;                  // levels below are not drawn (-1000 = no floor)
    const eq::SpectrumAnalyzer* peakSource() const;
    int hitPeak (juce::Point<float>) const;
    void grabPeak (int peakIndex, const juce::MouseEvent&);
    void drawReadout (juce::Graphics&, int b);
    void drawCursorInfo (juce::Graphics&);
    void drawHint (juce::Graphics&);
    float spectrumLevelAt (double freq) const;
    void drawPiano (juce::Graphics&);
    void showViewMenu();
    bool viewFlag (const char* name) const;   // GUI preferences saved with the project
    void setViewFlag (const char* name, bool on);
    bool isZoomed() const { return axis.lo > 10.001 || axis.hi < 29999.0; }
    static constexpr float kPianoHeight = 14.0f;

    PrismEQProcessor& proc;
    eq::SpectrumAnalyzer pre, post, side;    // side = external sidechain spectrum
    display::FreqAxis axis;

    // EQ Sketch state
    bool sketchMode = false, sketching = false;
    std::vector<double> sketchDb = std::vector<double> ((size_t) eq::SketchGrid::size, 0.0);
    std::vector<bool> sketchDrawn = std::vector<bool> ((size_t) eq::SketchGrid::size, false);
    juce::Point<float> lastSketchPoint;
    juce::TextButton sketchBtn;
    void sketchTo (juce::Point<float> p);
    void drawSketch (juce::Graphics&);

    // EQ Match state: long-term spectra of the reference and of this track
    MatchPanel matchPanel;
    juce::TextButton matchBtn;
    eq::SpectrumAverager matchRef, matchSrc;
    bool learningRef = false, learningSrc = false;
    std::vector<double> savedReference;              // reference grid (dB), kept in the project state
    std::vector<eq::SketchBand> matchProposal;
    void updateMatchStatus();
    void proposeMatch();
    void drawMatchProposal (juce::Graphics&);
    int matchStatusTick = 0;

    // Dynamic correction history (5 s at 30 fps) per band, for the trace at the bottom
    static constexpr int kHistory = 150;
    std::array<std::array<float, kHistory>, kNumBands> dynHistory {};
    int historyPos = 0;
    void drawDynamicTrace (juce::Graphics&);
    void drawDynamicHelp (juce::Graphics&);

    std::array<bool, kNumBands> selected {};
    int primary = -1, hovered = -1, hoveredPeak = -1;

    // ---- other instances ----
    InstancePanel tracksPanel;
    juce::TextButton tracksBtn;
    bool tracksOn = false;
    int focusId = 0, hoveredSpot = -1, tracksTick = 0;              // focusId: compare with this instance only (0 = all)
    std::map<int, eq::CollisionMeter> meters;                       // by instance id
    std::array<float, eq::CollisionMeter::size> clash {};
    std::vector<CollisionSpot> spots;
    void initTracks();
    void releaseTracks();
    void updateTracks (double seconds);
    void layoutTracksPanel();
    void layoutSpots();
    int hitSpot (juce::Point<float>) const;
    void drawTracksBack (juce::Graphics&);
    void drawTracksFront (juce::Graphics&);
    juce::String spotHint() const;
    void instanceRemoved (PrismEQProcessor&) override;
    void instanceClaimed (PrismEQProcessor&, void*) override {}

    // Colour of a band = colour of its frequency (see Theme.h)
    juce::Colour bandColour (int b) const;
    juce::ColourGradient prismGradient (float alpha) const;   // the frequency colours across the plot
    void drawZones (juce::Graphics&);
    void drawTotalCurve (juce::Graphics&, float zeroY);

    // grabbing the summed curve to create a band
    float curveY (const std::vector<float>& curve, float x) const;
    bool hitCurve (juce::Point<float>) const;
    void startNewBandDrag (double freq, double gain, float q);
    bool hoveredCurve = false, pendingCurveGrab = false;

    // side handles of the selected band: drag them apart or together to change Q
    bool hasWidthHandles (int b) const;
    juce::Point<float> handlePos (int b, int dir) const;       // dir = -1 / +1
    int hitHandle (juce::Point<float>) const;                  // 0 = none, -1 / +1
    int hoveredHandle = 0, draggedHandle = 0, handleBand = -1;
    float handleGrabOffset = 0.0f;

    // small animations (updated by the timer)
    std::array<float, kNumBands> nodeGrow {}, nodePulse {}, nodeEnergy {};   // hover size, birth ring, level of the sound there
    std::array<bool, kNumBands> wasUsed {};
    void animate();

    // dragging nodes
    bool draggingNodes = false;
    struct DragStart { float freq = 0, gain = 0, q = 1; };
    std::array<DragStart, kNumBands> dragStart {};

    // lasso
    bool lassoActive = false;
    juce::Rectangle<float> lasso;

    juce::Point<float> mousePos;
    bool mouseInside = false;

    std::vector<double> colFreq;
    std::vector<float> total;
    std::array<std::vector<float>, kNumBands> bandCurve;
};
