#pragma once

#include "../PluginProcessor.h"
#include "../dsp/SpectrumAnalyzer.h"
#include "DisplayMath.h"
#include "../BandClipboard.h"
#include "../dsp/EQSketch.h"
#include "../dsp/SpectrumMatch.h"
#include "MatchPanel.h"

// Interactive EQ graph: spectrum, band curves, draggable band nodes.
//
// Mouse / keyboard:
//   double-click empty   create a Bell band          double-click node   band on/off
//   drag node            frequency + gain (Q for cut/notch/pass types), Shift = fine
//   wheel on node        Q (all selected bands if the node is selected)
//   Ctrl+click node      add / remove from selection  drag on empty area  lasso selection
//   Ctrl+A / Esc         select all / clear           Delete, Alt+click   delete band(s)
//   right-click node     menu (type, slope, routing, on/off, solo, delete)
//   right-click empty    view menu (zoom reset, piano keyboard, snap to notes)
//   Ctrl+wheel           horizontal zoom around the mouse   Alt+wheel   scroll left / right
class EQDisplay : public juce::Component, private juce::Timer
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

private:
    void timerCallback() override;
    juce::Rectangle<float> plotArea() const;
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
    void drawSpectrum (juce::Graphics&, const eq::SpectrumAnalyzer&, juce::Colour);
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

    std::array<bool, kNumBands> selected {};
    int primary = -1, hovered = -1, hoveredPeak = -1;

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
