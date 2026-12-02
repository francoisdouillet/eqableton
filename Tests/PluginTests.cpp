// PrismEQ acceptance test bench (cahier des charges, section 13).
//
// Loads the REAL compiled PrismEQ.vst3 like a DAW does, feeds it controlled
// signals and measures the output. Usage:
//     PrismEQTests [path/to/PrismEQ.vst3]
// Exit code 0 = all tests passed.

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <iostream>
#include "../Source/dsp/FilterDesign.h"
#include "../Source/dsp/BandSolo.h"
#include "../Source/dsp/SpectrumAnalyzer.h"
#include "../Source/gui/DisplayMath.h"
#include "../Source/Parameters.h"
#include "../Source/PresetManager.h"
#include "../Source/UndoHistory.h"
#include "../Source/BandClipboard.h"
#include "../Source/dsp/PhaseFIR.h"
#include "../Source/dsp/EQSketch.h"
#include "../Source/dsp/SpectrumMatch.h"
#include "../Source/dsp/SpectralDynamics.h"
#include "../Source/dsp/Character.h"
#include "../Source/dsp/CollisionMeter.h"

using namespace juce;

namespace
{
String gPluginPath;
int gPass = 0, gFail = 0;

void check (const String& name, bool ok, const String& detail = {})
{
    (ok ? gPass : gFail)++;
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name << (detail.isNotEmpty() ? "  ->  " + detail : String()) << std::endl;
}

void section (const String& s) { std::cout << "\n== " << s << " ==" << std::endl; }

String db (double v) { return String (v, 2) + " dB"; }

AudioPluginFormatManager& formats()
{
    static AudioPluginFormatManager fm;
    static bool init = false;
    if (! init) { fm.addDefaultFormats(); init = true; }
    return fm;
}

// ---------------------------------------------------------------------------
// One hosted plugin instance + helpers to set parameters in plain units.
struct Rig
{
    std::unique_ptr<AudioPluginInstance> p;
    double sr;
    int bs, nch = 2;
    bool layoutOk = true;

    Rig (double sampleRate, int blockSize, bool mono = false) : sr (sampleRate), bs (blockSize)
    {
        OwnedArray<PluginDescription> types;
        for (auto* f : formats().getFormats())
            if (f->getName() == "VST3")
                f->findAllTypesForFile (types, gPluginPath);
        if (types.isEmpty()) throw std::runtime_error ("VST3 not found: " + gPluginPath.toStdString());

        String err;
        p = formats().createPluginInstance (*types[0], sr, bs, err);
        if (p == nullptr) throw std::runtime_error ("Load failed: " + err.toStdString());

        if (mono)
        {
            auto l = p->getBusesLayout();
            l.inputBuses.getReference (0) = AudioChannelSet::mono();
            l.outputBuses.getReference (0) = AudioChannelSet::mono();
            layoutOk = p->setBusesLayout (l);
        }
        p->prepareToPlay (sr, bs);
        nch = p->getTotalNumOutputChannels();
    }
    ~Rig() { if (p) p->releaseResources(); }

    AudioProcessorParameter* param (const String& name)
    {
        for (auto* q : p->getParameters())
            if (q->getName (128) == name) return q;
        throw std::runtime_error ("Parameter not found: " + name.toStdString());
    }

    static float toNorm (const String& what, float v)
    {
        if (what == "Frequence")       return std::log (v / 10.0f) / std::log (3000.0f);
        if (what == "Q")               return std::log (v / 0.025f) / std::log (1600.0f);
        if (what == "Gain" || what == "Plage dynamique") return (v + 30.0f) / 60.0f;
        if (what == "Seuil")           return (v + 80.0f) / 80.0f;
        if (what == "Entree")          return (v + 24.0f) / 48.0f;
        if (what == "Detection")       return v / 2.0f;           // Crete, RMS, Spectral
        if (what == "Intensite spectrale") return v / 100.0f;
        if (what == "Filtre detecteur frequence") return std::log (v / 20.0f) / std::log (1000.0f);
        if (what == "Filtre detecteur Q") return std::log (v / 0.1f) / std::log (100.0f);
        if (what == "Attaque")         return std::log (v / 0.1f) / std::log (5000.0f);
        if (what == "Relachement")     return std::log (v / 5.0f) / std::log (1000.0f);
        if (what == "Type")            return v / (float) (eq::NumTypes - 1);
        if (what == "Pente")           return v / (float) (eq::numSlopes - 1);
        if (what == "Stereo")          return v / 4.0f;
        return v; // bools
    }

    void set (int band, const String& what, float plain)
    {
        param ("Bande " + String (band + 1) + " " + what)->setValueNotifyingHost (toNorm (what, plain));
    }

    float get (int band, const String& what) { return param ("Bande " + String (band + 1) + " " + what)->getValue(); }

    // Convenience: create a band in one call
    void band (int b, int type, float freq, float gain, float q, int slope = 1, int stereo = 0)
    {
        set (b, "Type", (float) type); set (b, "Frequence", freq); set (b, "Gain", gain);
        set (b, "Q", q); set (b, "Pente", (float) slope); set (b, "Stereo", (float) stereo);
        set (b, "On", 1.0f); set (b, "Existe", 1.0f);
    }

    // Process a whole buffer through the plugin in host-sized blocks
    void run (AudioBuffer<float>& io)
    {
        MidiBuffer midi;
        const int total = io.getNumSamples();
        for (int s = 0; s < total; s += bs)
        {
            const int len = jmin (bs, total - s);
            AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), s, len);
            p->processBlock (view, midi);
        }
    }

    // Sine through the plugin; returns per-channel gain (dB) over the last 40 %.
    std::vector<double> sineGain (double freq, float ampL = 0.25f, float ampR = 0.25f, double seconds = 1.0)
    {
        const int n = (int) (sr * seconds);
        AudioBuffer<float> io (nch, n), ref (nch, n);
        for (int i = 0; i < n; ++i)
        {
            const float s = (float) std::sin (2.0 * MathConstants<double>::pi * freq * i / sr);
            for (int c = 0; c < nch; ++c)
            {
                const float v = s * (c == 0 ? ampL : ampR);
                io.setSample (c, i, v);
                ref.setSample (c, i, v);
            }
        }
        run (io);
        std::vector<double> g;
        const int start = (int) (n * 0.6);
        for (int c = 0; c < nch; ++c)
        {
            const double out = io.getRMSLevel (c, start, n - start), in = ref.getRMSLevel (c, start, n - start);
            g.push_back (20.0 * std::log10 (jmax (out, 1e-12) / jmax (in, 1e-12)));
        }
        return g;
    }

    void settle (double seconds = 0.1) { sineGain (1000.0, 0.0f, 0.0f, seconds); }
};

// The plugin's own saved state (PARAMS xml), extracted from the host's VST3 envelope.
std::unique_ptr<XmlElement> pluginStateXml (AudioPluginInstance& p)
{
    MemoryBlock host, inner;
    p.getStateInformation (host);
    auto outer = AudioProcessor::getXmlFromBinary (host.getData(), (int) host.getSize());
    if (outer == nullptr || outer->getChildByName ("IComponent") == nullptr) return {};
    inner.fromBase64Encoding (outer->getChildByName ("IComponent")->getAllSubText());
    return AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
}

double stateValue (AudioPluginInstance& p, const char* id)
{
    auto x = pluginStateXml (p);
    auto* e = x != nullptr ? x->getChildByAttribute ("id", id) : nullptr;
    return e != nullptr ? e->getDoubleAttribute ("value", -999.0) : -999.0;
}

double model (std::initializer_list<eq::Cascade> cs, double f, double sr)
{
    double s = 0;
    for (auto& c : cs) s += eq::magnitudeDb (c, f, sr);
    return s;
}

// Click detector. For a sine of amplitude A and angular step w, the second
// difference |y[n+1] - 2y[n] + y[n-1]| never exceeds A * w^2, even while A changes
// smoothly. A discontinuity (click) produces a second difference far above that.
// Returns max second difference / (peak amplitude * w^2): ~1 = smooth, >> 1 = click.
double clickRatio (const AudioBuffer<float>& b, int ch, int from, int to, double w)
{
    double d2 = 0, peak = 1e-9;
    for (int i = jmax (1, from); i < jmin (to, b.getNumSamples() - 1); ++i)
    {
        d2 = jmax (d2, (double) std::abs (b.getSample (ch, i + 1) - 2.0f * b.getSample (ch, i) + b.getSample (ch, i - 1)));
        peak = jmax (peak, (double) std::abs (b.getSample (ch, i)));
    }
    return d2 / (peak * w * w);
}

// Run a 1 kHz sine, apply `change` at 0.5 s (between two blocks), return click ratio.
template <typename Fn>
double clickTest (Rig& r, Fn change)
{
    const int n = (int) r.sr, at = (n / 2 / r.bs) * r.bs;
    AudioBuffer<float> io (r.nch, n);
    for (int i = 0; i < n; ++i)
        for (int c = 0; c < r.nch; ++c)
            io.setSample (c, i, 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / r.sr));
    MidiBuffer midi;
    for (int s = 0; s < n; s += r.bs)
    {
        if (s == at) change();
        AudioBuffer<float> view (io.getArrayOfWritePointers(), r.nch, s, jmin (r.bs, n - s));
        r.p->processBlock (view, midi);
    }
    const double w = 2.0 * MathConstants<double>::pi * 1000.0 / r.sr;
    return clickRatio (io, 0, at - (int) (r.sr * 0.01), at + (int) (r.sr * 0.05), w);
}

// ---------------------------------------------------------------------------
void testLoad()
{
    section ("Chargement");
    Rig r (48000, 512);
    check ("Nom du plugin = PrismEQ", r.p->getName() == "PrismEQ", r.p->getName());
    // 6 global + 24 x 10 band parameters; our own "Bypass" is the host bypass (no extra wrapper parameter)
    const auto& ps = r.p->getParameters();
    check ("468 parametres exposes a l'hote (11 globaux + 24 x 19 + 1 programme)", ps.size() == 468, String (ps.size()));
    auto* bypass = r.p->getBypassParameter();
    check ("Le bypass de l'hote est le parametre Bypass de PrismEQ", bypass != nullptr && bypass->getName (64) == "Bypass",
           bypass != nullptr ? bypass->getName (64) : String ("aucun"));
    check ("Latence = 0 (mode zero latency)", r.p->getLatencySamples() == 0, String (r.p->getLatencySamples()));
    check ("Stereo 2 in / 2 out", r.p->getTotalNumInputChannels() == 2 && r.nch == 2);
}

void testNeutral()
{
    section ("Neutralite (aucun traitement non demande)");
    Rig r (48000, 512);
    const int n = 48000;
    AudioBuffer<float> io (2, n), ref (2, n);
    Random rnd (1);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i) { const float v = rnd.nextFloat() * 2.0f - 1.0f; io.setSample (c, i, v); ref.setSample (c, i, v); }
    r.run (io);
    float maxDiff = 0;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i) maxDiff = jmax (maxDiff, std::abs (io.getSample (c, i) - ref.getSample (c, i)));
    check ("Sans bande : sortie identique a l'entree (bruit blanc)", maxDiff == 0.0f, "ecart max " + String (maxDiff));

    r.band (0, eq::Bell, 1000, 0.0f, 1.0f);
    r.settle();
    const auto g = r.sineGain (1000);
    check ("Bande Bell a 0 dB : transparente", std::abs (g[0]) < 0.001, db (g[0]));
}

void testFrequencyAndGain()
{
    section ("Frequence et gain (sinus 100 Hz / 1 kHz / 10 kHz, Bell +6 dB Q 1)");
    for (double f : { 100.0, 1000.0, 10000.0 })
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, (float) f, 6.0f, 1.0f);
        r.settle();
        const double at = r.sineGain (f)[0], far = r.sineGain (f / 8.0)[0];
        check ("Bell " + String (f, 0) + " Hz : +6 dB a la frequence centrale", std::abs (at - 6.0) < 0.1, db (at));
        check ("Bell " + String (f, 0) + " Hz : ~0 dB trois octaves en dessous", std::abs (far) < 0.3, db (far));
    }
}

void testCurveMatchesEngine()
{
    section ("Courbe affichee = moteur audio (Q, shelves, notch, tilt, somme)");
    const double sr = 48000;
    struct Case { const char* name; int type; float f, g, q; int slope; };
    const Case cases[] = {
        { "Bell Q 0.5 (large)",   eq::Bell,      1000, 6, 0.5f, 1 },
        { "Bell Q 8 (etroit)",    eq::Bell,      1000, 6, 8.0f, 1 },
        { "Low shelf +6",         eq::LowShelf,  200,  6, 0.707f, 1 },
        { "High shelf -6",        eq::HighShelf, 5000, -6, 0.707f, 1 },
        { "Tilt +6",              eq::TiltShelf, 1000, 6, 0.707f, 1 },
        { "Notch Q 4",            eq::Notch,     1000, 0, 4.0f, 1 },
        { "Band pass Q 1",        eq::BandPass,  1000, 0, 1.0f, 1 },
    };
    for (auto& c : cases)
    {
        Rig r (sr, 512);
        r.band (0, c.type, c.f, c.g, c.q, c.slope);
        r.settle();
        const auto cas = eq::design (c.type, c.f, c.g, c.q, eq::slopeFromIndex (c.slope), sr);
        double worst = 0; String where;
        for (double f : { 60.0, 300.0, 700.0, 1200.0, 3000.0, 9000.0 })
        {
            const double m = r.sineGain (f)[0], e = model ({ cas }, f, sr);
            if (e > -60.0 && std::abs (m - e) > worst) { worst = std::abs (m - e); where = String (f, 0) + " Hz: mesure " + db (m) + " / courbe " + db (e); }
        }
        check (String (c.name) + " : ecart mesure/courbe < 0.1 dB", worst < 0.1, "pire " + where);
    }

    // All-pass: flat magnitude, and a sine at the centre frequency comes out inverted (-180 deg)
    {
        Rig r (sr, 512);
        r.band (0, eq::AllPass, 1000, 0, 1.0f);
        r.settle();
        double worst = 0;
        for (double f : { 50.0, 300.0, 1000.0, 3000.0, 15000.0 }) worst = jmax (worst, std::abs (r.sineGain (f)[0]));
        check ("Passe-tout : magnitude plate (0 dB partout)", worst < 0.01, "pire " + db (worst));

        const int n = (int) sr;
        AudioBuffer<float> io (2, n), ref (2, n);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c) { const float v = 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / sr); io.setSample (c, i, v); ref.setSample (c, i, v); }
        r.run (io);
        double xy = 0, xx = 0;
        for (int i = n / 2; i < n; ++i) { xy += io.getSample (0, i) * ref.getSample (0, i); xx += ref.getSample (0, i) * ref.getSample (0, i); }
        check ("Passe-tout : phase -180 deg a la frequence centrale (correlation ~ -1)", xy / xx < -0.99, "correlation " + String (xy / xx, 3));
    }

    // Q width: narrow band must be narrower than wide band
    Rig a (sr, 512), b (sr, 512);
    a.band (0, eq::Bell, 1000, 6, 0.5f); b.band (0, eq::Bell, 1000, 6, 8.0f);
    a.settle(); b.settle();
    const double wa = a.sineGain (1500)[0], wb = b.sineGain (1500)[0];
    check ("Q : a 1.5 kHz la bande large agit plus que l'etroite", wa > wb + 2.0, "Q0.5 " + db (wa) + " / Q8 " + db (wb));

    // Summation
    Rig s (sr, 512);
    s.band (0, eq::Bell, 200, 4, 1); s.band (1, eq::Bell, 2000, -6, 1); s.band (2, eq::HighShelf, 8000, 3, 0.707f);
    s.settle();
    const auto c0 = eq::design (eq::Bell, 200, 4, 1, eq::slopeFromIndex (1), sr), c1 = eq::design (eq::Bell, 2000, -6, 1, eq::slopeFromIndex (1), sr), c2 = eq::design (eq::HighShelf, 8000, 3, 0.707, eq::slopeFromIndex (1), sr);
    double worst = 0;
    for (double f : { 100.0, 200.0, 700.0, 2000.0, 10000.0 })
        worst = jmax (worst, std::abs (s.sineGain (f)[0] - model ({ c0, c1, c2 }, f, sr)));
    check ("Somme de 3 bandes = somme des courbes", worst < 0.1, "pire ecart " + db (worst));
}

void testCuts()
{
    section ("Filtres coupe-bas / coupe-haut (pente et attenuation)");
    struct Case { int type; float f; int slope; double testF; double expect; };
    // Butterworth: -3 dB at cutoff, then ~slope dB per octave
    const Case cases[] = {
        { eq::LowCut, 100, 1, 25, -24 }, { eq::LowCut, 100, 3, 25, -48 }, { eq::LowCut, 100, 5, 50, -48 },
        { eq::HighCut, 1000, 0, 4000, -12.3 }, { eq::HighCut, 1000, 3, 2000, -24 }, { eq::HighCut, 1000, 5, 2000, -48 },
    };
    for (auto& c : cases)
    {
        Rig r (48000, 512);
        r.band (0, c.type, c.f, 0, 0.7071f, c.slope);
        r.settle();
        const double atCut = r.sineGain (c.f)[0], away = r.sineGain (c.testF)[0];
        const double pass = r.sineGain (c.type == eq::LowCut ? c.f * 10 : c.f / 10)[0];
        const String n = String (c.type == eq::LowCut ? "Coupe-bas " : "Coupe-haut ") + String (c.f, 0) + " Hz " + String (eq::slopeDb[c.slope]) + " dB/oct";
        check (n + " : -3 dB a la coupure", std::abs (atCut + 3.01) < 0.1, db (atCut));
        check (n + " : attenuation a " + String (c.testF, 0) + " Hz ~ " + db (c.expect), std::abs (away - c.expect) < 1.5, db (away));
        check (n + " : bande passante intacte", std::abs (pass) < 0.1, db (pass));
    }
}

void testSampleRatesAndBlocks()
{
    section ("Frequences d'echantillonnage et tailles de buffer");
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0 })
        for (int bs : { 64, 333, 1024 })
        {
            Rig r (sr, bs);
            r.band (0, eq::Bell, 1000, 6, 1); r.band (1, eq::LowCut, 40, 0, 0.7071f, 3);
            r.settle();
            const double g = r.sineGain (1000)[0];
            check (String (sr / 1000.0, 1) + " kHz / buffer " + String (bs) + " : Bell +6 dB a 1 kHz", std::abs (g - 6.0) < 0.1, db (g));
        }
}

void testStereo()
{
    section ("Stereo, Left/Right, Mid/Side, mono");
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 6, 1, 1, eq::LeftOnly);
        r.settle();
        const auto g = r.sineGain (1000);
        check ("Bande Left : gauche +6 dB, droite inchangee", std::abs (g[0] - 6) < 0.1 && std::abs (g[1]) < 0.01, "L " + db (g[0]) + " / R " + db (g[1]));
    }
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 6, 1, 1, eq::RightOnly);
        r.settle();
        const auto g = r.sineGain (1000);
        check ("Bande Right : droite +6 dB, gauche inchangee", std::abs (g[1] - 6) < 0.1 && std::abs (g[0]) < 0.01, "L " + db (g[0]) + " / R " + db (g[1]));
    }
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, -12, 1, 1, eq::SideOnly);
        r.settle();
        const auto g = r.sineGain (1000);
        check ("Signal mono centre + bande Side -12 dB : aucun changement", std::abs (g[0]) < 0.01 && std::abs (g[1]) < 0.01, "L " + db (g[0]) + " / R " + db (g[1]));
    }
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 6, 1, 1, eq::MidOnly);
        r.settle();
        const auto g = r.sineGain (1000);
        check ("Signal mono centre + bande Mid +6 dB : +6 dB sur L et R", std::abs (g[0] - 6) < 0.1 && std::abs (g[1] - 6) < 0.1, "L " + db (g[0]) + " / R " + db (g[1]));
    }
    {
        // Pure side signal (L = -R): only the Side band must act
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 6, 1, 1, eq::MidOnly);
        r.band (1, eq::Bell, 1000, -6, 1, 1, eq::SideOnly);
        r.settle();
        const auto g = r.sineGain (1000, 0.25f, -0.25f);
        check ("Signal Side pur (L=-R) : seule la bande Side agit (-6 dB)", std::abs (g[0] + 6) < 0.1 && std::abs (g[1] + 6) < 0.1, "L " + db (g[0]) + " / R " + db (g[1]));
    }
    {
        Rig r (48000, 512, true);
        check ("Configuration mono acceptee", r.layoutOk && r.nch == 1, "canaux " + String (r.nch));
        if (r.nch == 1)
        {
            r.band (0, eq::Bell, 1000, 6, 1);
            r.band (1, eq::Bell, 1000, -12, 1, 1, eq::SideOnly);
            r.settle();
            const double g = r.sineGain (1000)[0];
            check ("Mono : Bell +6 dB appliquee, bande Side ignoree, pas de crash", std::abs (g - 6) < 0.1, db (g));
        }
    }
}

void testState()
{
    section ("Sauvegarde / restauration de l'etat");
    MemoryBlock state;
    std::vector<float> values;
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 345, 4.5f, 2.2f);
        r.band (5, eq::HighCut, 9876, 0, 1.3f, 6, eq::SideOnly);
        r.band (23, eq::TiltShelf, 700, -3.3f, 0.8f, 1, eq::MidOnly);
        r.set (5, "On", 0.0f);
        r.set (0, "Plage dynamique", -7.0f);
        r.param ("Sortie")->setValueNotifyingHost (0.3f);
        r.settle();
        for (auto* q : r.p->getParameters()) values.push_back (q->getValue());
        r.p->getStateInformation (state);
    }
    {
        // Seen from the host, the VST3 state is a JUCE envelope <VST3PluginState> whose
        // <IComponent> element holds (base64) the plugin's own state: open it.
        auto outer = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        auto* comp = outer != nullptr ? outer->getChildByName ("IComponent") : nullptr;
        MemoryBlock inner;
        if (comp != nullptr) inner.fromBase64Encoding (comp->getAllSubText());
        auto xml = AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
        check ("L'etat sauvegarde porte un numero de version (9)", xml != nullptr && xml->getIntAttribute ("stateVersion") == 9,
               xml != nullptr ? "stateVersion = " + xml->getStringAttribute ("stateVersion", "absent") : String ("etat PrismEQ introuvable dans l'enveloppe VST3"));

        // Simulate a project saved with PrismEQ 1.0.0: no version, no input / bypass parameters
        if (xml != nullptr)
        {
            check ("L'etat contient bien les parametres Entree et Bypass", xml->getChildByAttribute ("id", "input") != nullptr && xml->getChildByAttribute ("id", "bypass") != nullptr);
            xml->removeAttribute ("stateVersion");
            for (auto* id : { "input", "bypass" })
                if (auto* e = xml->getChildByAttribute ("id", id)) xml->removeChildElement (e, true);
            MemoryBlock oldInner;
            AudioProcessor::copyXmlToBinary (*xml, oldInner);
            comp->deleteAllTextElements();
            comp->addTextElement (oldInner.toBase64Encoding());
            MemoryBlock oldState;
            AudioProcessor::copyXmlToBinary (*outer, oldState);

            Rig r3 (48000, 512);
            r3.param ("Entree")->setValueNotifyingHost (0.9f);
            r3.param ("Bypass")->setValueNotifyingHost (1.0f);
            r3.settle();   // hosted parameter changes reach the plugin with the next audio block
            const double inBefore = stateValue (*r3.p, "input"), byBefore = stateValue (*r3.p, "bypass");
            check ("(precondition) avant chargement : Entree +19.2 dB et Bypass actif dans le plugin",
                   std::abs (inBefore - 19.2) < 0.05 && byBefore > 0.5, "Entree " + String (inBefore, 2) + ", Bypass " + String (byBefore, 0));

            r3.p->setStateInformation (oldState.getData(), (int) oldState.getSize());
            r3.settle();
            // Read what the plugin itself now holds (not the host-side cache)
            const double in = stateValue (*r3.p, "input"), by = stateValue (*r3.p, "bypass"), g0 = stateValue (*r3.p, "b0_gain");
            check ("Ancien projet (v1.0.0) : charge, Entree/Bypass remis par defaut", std::abs (in) < 1e-4 && by < 0.5 && std::abs (g0 - 4.5) < 1e-3,
                   "Entree " + String (in, 2) + " dB, Bypass " + String (by, 0) + ", gain bande 1 " + String (g0, 2) + " dB");
        }
    }

    Rig r2 (48000, 512);
    r2.p->setStateInformation (state.getData(), (int) state.getSize());
    r2.settle();
    int mismatches = 0; String first;
    auto params = r2.p->getParameters();
    for (int i = 0; i < jmin (params.size(), (int) values.size()); ++i)
        if (std::abs (params[i]->getValue() - values[(size_t) i]) > 1e-5f)
        {
            if (mismatches++ == 0) first = params[i]->getName (64) + " " + String (values[(size_t) i]) + " -> " + String (params[i]->getValue());
        }
    check ("Les 468 parametres sont restaures a l'identique", mismatches == 0, mismatches == 0 ? String ("taille " + String ((int) state.getSize()) + " octets") : String (mismatches) + " differences, ex. " + first);
}

void testTextEntry()
{
    section ("Saisie des valeurs au clavier");
    Rig r (48000, 512);
    auto* f = r.param ("Bande 1 Frequence");
    const float expect = Rig::toNorm ("Frequence", 1200.0f);
    const float got = f->getValueForText ("1.2 kHz");
    check ("\"1.2 kHz\" -> 1200 Hz", std::abs (got - expect) < 1e-3f, "obtenu " + f->getText (got, 32));
    for (auto [txt, hz] : { std::pair<const char*, float> { "1.2k", 1200.0f }, { "1,5 kHz", 1500.0f }, { "250 Hz", 250.0f } })
    {
        const float v = f->getValueForText (txt);
        check ("\"" + String (txt) + "\" -> " + String (hz, 0) + " Hz", std::abs (v - Rig::toNorm ("Frequence", hz)) < 1e-3f, "obtenu " + f->getText (v, 32));
    }
    const float got2 = f->getValueForText ("440");
    check ("\"440\" -> 440 Hz", std::abs (got2 - Rig::toNorm ("Frequence", 440.0f)) < 1e-3f, "obtenu " + f->getText (got2, 32));
    auto* g = r.param ("Bande 1 Gain");
    const float got3 = g->getValueForText ("-4.5 dB");
    check ("\"-4.5 dB\" -> -4.5 dB", std::abs (got3 - Rig::toNorm ("Gain", -4.5f)) < 1e-3f, "obtenu " + g->getText (got3, 32));
    {
        Rig shown (48000, 512);
        shown.set (0, "Frequence", 304.7192f);
        const auto text = shown.param ("Bande 1 Frequence")->getText (shown.param ("Bande 1 Frequence")->getValue(), 64);
        check ("Affichage : frequence arrondie (305 Hz, pas 304.7192 Hz)", text == "305 Hz", text);
    }
}

void testNaN()
{
    section ("Robustesse NaN / Inf");
    Rig r (48000, 512);
    r.band (0, eq::Bell, 1000, 6, 1); r.band (1, eq::LowCut, 30, 0, 0.7071f, 3);
    r.settle();
    AudioBuffer<float> bad (2, 512);
    for (int i = 0; i < 512; ++i)
    {
        bad.setSample (0, i, i == 100 ? std::numeric_limits<float>::quiet_NaN() : 0.1f);
        bad.setSample (1, i, i == 200 ? std::numeric_limits<float>::infinity() : 0.1f);
    }
    r.run (bad);
    const auto g = r.sineGain (1000, 0.25f, 0.25f, 0.5);
    check ("Apres un NaN/Inf en entree, la sortie redevient normale", std::isfinite (g[0]) && std::isfinite (g[1]) && std::abs (g[0] - 6) < 0.1,
           "L " + db (g[0]) + " / R " + db (g[1]));
}

void testClicks()
{
    section ("Absence de clics lors des changements (indice de discontinuite : ~1 = lisse, seuil 1.5)");
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1000, 0, 1); r.settle();
        const double k = clickTest (r, [&] { r.set (0, "Gain", 12.0f); });
        check ("Gain 0 -> +12 dB instantane", k < 1.5, String (k, 2));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 300, 9, 2); r.settle();
        const double k = clickTest (r, [&] { r.set (0, "Frequence", 3000.0f); });
        check ("Frequence 300 Hz -> 3 kHz instantane", k < 1.5, String (k, 2));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1000, 9, 1); r.settle();
        const double k = clickTest (r, [&] { r.set (0, "Type", (float) eq::LowShelf); });
        check ("Changement de type Bell -> Low shelf", k < 1.5, String (k, 2));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::LowCut, 200, 0, 0.7071f, 1); r.settle();
        const double k = clickTest (r, [&] { r.set (0, "Pente", 5.0f); });
        check ("Changement de pente 12 -> 48 dB/oct", k < 1.5, String (k, 2));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1000, 9, 1); r.settle();
        const double k = clickTest (r, [&] { r.set (0, "On", 0.0f); });
        check ("Desactivation d'une bande (+9 dB)", k < 1.5, String (k, 2));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1000, 9, 1); r.set (0, "On", 0.0f); r.settle();
        const double k = clickTest (r, [&] { r.set (0, "On", 1.0f); });
        check ("Activation d'une bande (+9 dB)", k < 1.5, String (k, 2));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1000, 9, 1); r.settle();
        const double k = clickTest (r, [&] { r.set (0, "Stereo", (float) eq::LeftOnly); });
        check ("Changement de routage Stereo -> Left", k < 1.5, String (k, 2));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1000, 9, 1); r.settle();
        const double k = clickTest (r, [&] { r.param ("Bypass")->setValueNotifyingHost (1.0f); });
        check ("Bypass global (+9 dB -> signal direct)", k < 1.5, String (k, 2));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1000, 0, 1); r.settle();
        const double k = clickTest (r, [&] { r.param ("Entree")->setValueNotifyingHost (Rig::toNorm ("Entree", 12.0f)); });
        check ("Gain d'entree 0 -> +12 dB instantane", k < 1.5, String (k, 2));
    }
    {
        // Several structural changes within a few ms: no click, and the last one wins
        Rig r (48000, 64);
        r.band (0, eq::Bell, 1000, 6, 1); r.settle();
        const int n = 48000;
        AudioBuffer<float> io (2, n);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c) io.setSample (c, i, 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / 48000.0));
        MidiBuffer midi;
        for (int s = 0; s < n; s += 64)
        {
            if (s == 9600)  r.set (0, "Type", (float) eq::LowShelf);
            if (s == 9728)  r.set (0, "Type", (float) eq::HighShelf);
            if (s == 9856)  r.set (0, "Type", (float) eq::Bell);
            if (s == 9920)  r.set (0, "Gain", -6.0f);
            AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, s, 64);
            r.p->processBlock (view, midi);
        }
        const double k = clickRatio (io, 0, 9000, 14000, 2.0 * MathConstants<double>::pi * 1000.0 / 48000.0);
        check ("3 changements de type en 6 ms : pas de clic", k < 1.5, String (k, 2));
        const double g = r.sineGain (1000)[0];
        check ("... et le dernier reglage est bien applique (Bell -6 dB)", std::abs (g + 6.0) < 0.1, db (g));
    }
}

void testGlobal()
{
    section ("Gain d'entree, bypass global");
    {
        Rig r (48000, 512);
        r.param ("Entree")->setValueNotifyingHost (Rig::toNorm ("Entree", 6.0f));
        r.settle (0.3);
        const double g = r.sineGain (1000)[0];
        check ("Gain d'entree +6 dB", std::abs (g - 6.0) < 0.05, db (g));
    }
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 9, 1);
        r.param ("Entree")->setValueNotifyingHost (Rig::toNorm ("Entree", 6.0f));
        r.param ("Bypass")->setValueNotifyingHost (1.0f);
        r.settle (0.3);
        const int n = 24000;
        AudioBuffer<float> io (2, n), ref (2, n);
        Random rnd (7);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) { const float v = rnd.nextFloat() - 0.5f; io.setSample (c, i, v); ref.setSample (c, i, v); }
        r.run (io);
        float maxDiff = 0;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) maxDiff = jmax (maxDiff, std::abs (io.getSample (c, i) - ref.getSample (c, i)));
        check ("Bypass actif : sortie identique a l'entree (bande +9 dB et entree +6 dB ignorees)", maxDiff == 0.0f, "ecart max " + String (maxDiff));

        r.param ("Bypass")->setValueNotifyingHost (0.0f);
        r.settle (0.1);
        const double g = r.sineGain (1000)[0];
        check ("Bypass desactive : traitement retabli (+6 entree +9 bande = +15 dB)", std::abs (g - 15.0) < 0.1, db (g));
    }
    {
        // Host-side bypass path (hosts that call processBlockBypassed)
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 9, 1);
        r.settle (0.3);
        const int n = 24000;
        AudioBuffer<float> io (2, n), ref (2, n);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i) { const float v = 0.2f * (float) std::sin (i * 0.05); io.setSample (c, i, v); ref.setSample (c, i, v); }
        MidiBuffer midi;
        for (int s = 0; s < n; s += 512)
        {
            AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, s, jmin (512, n - s));
            r.p->processBlockBypassed (view, midi);
        }
        float maxDiff = 0;
        for (int i = n / 2; i < n; ++i) maxDiff = jmax (maxDiff, std::abs (io.getSample (0, i) - ref.getSample (0, i)));
        check ("processBlockBypassed de l'hote : signal direct", maxDiff == 0.0f, "ecart max " + String (maxDiff));
    }
    {
        // Very large host block (> internal chunk size)
        Rig r (48000, 8192);
        r.band (0, eq::Bell, 1000, 6, 1);
        r.settle (0.3);
        const double g = r.sineGain (1000)[0];
        check ("Buffer hote de 8192 echantillons : Bell +6 dB", std::abs (g - 6.0) < 0.1, db (g));
    }
}

// Dynamic Bell at 1 kHz, gain 0, threshold -20 dB, given range / attack / release / detection
void setupDynamic (Rig& r, float range = -12.0f, float atk = 5.0f, float rel = 80.0f, bool rms = false, bool external = false, bool on = true)
{
    r.band (0, eq::Bell, 1000, 0, 1);
    r.set (0, "Plage dynamique", range);
    r.set (0, "Seuil", -20.0f);
    r.set (0, "Attaque", atk);
    r.set (0, "Relachement", rel);
    r.set (0, "Detection", rms ? 1.0f : 0.0f);
    r.set (0, "Source", external ? 1.0f : 0.0f);
    r.set (0, "Dynamique", on ? 1.0f : 0.0f);
}

// 1 kHz sine whose level jumps from dbBefore to dbAfter at 0.5 s. Returns the time (ms after
// the jump) at which the band's correction (output/input, 2 ms windows) first satisfies `reached`.
template <typename Pred>
double stepResponseMs (Rig& r, float dbBefore, float dbAfter, double seconds, Pred&& reached, double skipMs = 0.0)
{
    const int n = (int) (r.sr * seconds), stepAt = (int) (r.sr * 0.5);
    AudioBuffer<float> io (2, n), ref (2, n);
    for (int i = 0; i < n; ++i)
    {
        const float a = Decibels::decibelsToGain (i < stepAt ? dbBefore : dbAfter);
        const float v = a * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / r.sr);
        for (int c = 0; c < 2; ++c) { io.setSample (c, i, v); ref.setSample (c, i, v); }
    }
    r.run (io);
    const int win = (int) (r.sr * 0.002);
    for (int s = stepAt + (int) (r.sr * skipMs / 1000.0); s + win <= n; s += win)
    {
        const double g = 20.0 * std::log10 (io.getRMSLevel (0, s, win) / jmax (1e-12f, ref.getRMSLevel (0, s, win)));
        if (reached (g)) return (s + win - stepAt) * 1000.0 / r.sr;
    }
    return 1e9;
}

void testDynamic()
{
    section ("EQ dynamique (Cloche 1 kHz, seuil -20 dB)");
    auto steady = [] (float ampDb, float range = -12.0f, bool rms = false, bool on = true)
    {
        Rig r (48000, 512);
        setupDynamic (r, range, 5.0f, 80.0f, rms, false, on);
        const float a = Decibels::decibelsToGain (ampDb);
        return r.sineGain (1000, a, a, 1.0)[0];
    };
    const double low = steady (-40.0f), high = steady (-3.0f), mid = steady (-18.0f);
    check ("Sous le seuil (-40 dBFS) : correction ~0 dB", std::abs (low) < 0.3, db (low));
    check ("Au-dessus (-3 dBFS) : correction = plage (-12 dB)", std::abs (high + 12.0) < 1.0, db (high));
    check ("2 dB au-dessus du seuil : correction progressive ~-2 dB", std::abs (mid + 2.0) < 0.6, db (mid));
    const double up = steady (-3.0f, 6.0f);
    check ("Plage positive (+6 dB) : augmentation au-dessus du seuil", std::abs (up - 6.0) < 0.6, db (up));
    const double off = steady (-3.0f, -12.0f, false, false);
    check ("Interrupteur Dynamique off : aucune action meme au-dessus du seuil", std::abs (off) < 0.05, db (off));

    // Peak vs RMS: a sine's RMS is 3 dB below its peak
    const double pk = steady (-18.0f, -12.0f, false), rm = steady (-18.0f, -12.0f, true);
    check ("Detection crete : sinus crete -18 dBFS depasse le seuil de 2 dB", std::abs (pk + 2.0) < 0.6, db (pk));
    check ("Detection RMS : meme sinus (RMS -21 dB) sous le seuil", std::abs (rm) < 0.3, db (rm));

    // Attack: level jumps -40 -> -3 dBFS; time until the correction reaches -6 dB
    auto attackTime = [] (float atk)
    {
        Rig r (48000, 64);
        setupDynamic (r, -12.0f, atk, 80.0f);
        return stepResponseMs (r, -40.0f, -3.0f, 1.0, [] (double g) { return g <= -6.0; });
    };
    const double a1 = attackTime (1.0f), a100 = attackTime (100.0f);
    check ("Attaque 1 ms : correction -6 dB atteinte en < 8 ms", a1 < 8.0, String (a1, 1) + " ms");
    check ("Attaque 100 ms : correction -6 dB atteinte plus lentement (> 20 ms)", a100 > 20.0 && a100 < 200.0, String (a100, 1) + " ms");

    // Release: level drops -3 -> -24 dBFS (below threshold); time until the correction is back
    // above -3 dB. The first 10 ms are skipped: the filter still rings with the loud signal there.
    auto releaseTime = [] (float rel)
    {
        Rig r (48000, 64);
        setupDynamic (r, -12.0f, 5.0f, rel);
        return stepResponseMs (r, -3.0f, -24.0f, 2.5, [] (double g) { return g >= -3.0; }, 10.0);
    };
    const double r20 = releaseTime (20.0f), r500 = releaseTime (500.0f);
    check ("Relachement 20 ms : retour en < 80 ms", r20 > 10.0 && r20 < 80.0, String (r20, 1) + " ms");
    check ("Relachement 500 ms : retour nettement plus lent (> 400 ms)", r500 > 400.0 && r500 < 1800.0, String (r500, 1) + " ms");
}

void testSidechain()
{
    section ("EQ dynamique : declenchement par sidechain externe");
    // Main input: quiet 1 kHz sine (below threshold). Sidechain: loud 1 kHz sine.
    auto run = [] (bool external, bool connectSidechain)
    {
        Rig r (48000, 512);
        auto l = r.p->getBusesLayout();
        bool ok = true;
        if (connectSidechain)
        {
            ok = l.inputBuses.size() > 1;
            if (ok)
            {
                // like a DAW: buses can only change while the plugin is inactive
                r.p->releaseResources();
                l.inputBuses.getReference (1) = AudioChannelSet::stereo();
                ok = r.p->setBusesLayout (l);
                r.p->prepareToPlay (r.sr, r.bs);
            }
        }
        setupDynamic (r, -12.0f, 5.0f, 80.0f, false, external);
        const int chans = jmax (r.p->getTotalNumInputChannels(), r.p->getTotalNumOutputChannels());
        const int n = 48000;
        AudioBuffer<float> io (chans, n);
        const float quiet = Decibels::decibelsToGain (-40.0f), loud = Decibels::decibelsToGain (-3.0f);
        for (int i = 0; i < n; ++i)
        {
            const float s = (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / 48000.0);
            for (int c = 0; c < chans; ++c) io.setSample (c, i, (c < 2 ? quiet : loud) * s);
        }
        r.run (io);
        const double g = 20.0 * std::log10 (io.getRMSLevel (0, n / 2, n / 2) / (quiet / std::sqrt (2.0)));
        return std::make_pair (ok && (! connectSidechain || chans >= 4), g);
    };
    const auto ext = run (true, true), own = run (true, false), internal = run (false, true);
    check ("Entree sidechain stereo acceptee par le plugin", ext.first);
    check ("Source Sidechain : la piste calme est reduite de 12 dB par le sidechain fort", std::abs (ext.second + 12.0) < 1.0, db (ext.second));
    check ("Source Piste : le sidechain est ignore (piste sous le seuil -> 0 dB)", std::abs (internal.second) < 0.3, db (internal.second));
    check ("Source Sidechain sans sidechain branche : bande statique, pas de crash", std::abs (own.second) < 0.3, db (own.second));
}

// Detector ("side-chain") filter: which part of the trigger signal the band listens to
void testDetectorFilter()
{
    section ("EQ dynamique : filtre du detecteur (auto / manuel)");
    // band at 1 kHz triggered by the sidechain; the sidechain only contains 5 kHz
    auto run = [] (bool autoFilter, float scFreq)
    {
        Rig r (48000, 512);
        r.p->releaseResources();
        auto l = r.p->getBusesLayout();
        l.inputBuses.getReference (1) = AudioChannelSet::stereo();
        r.p->setBusesLayout (l);
        r.p->prepareToPlay (r.sr, r.bs);
        setupDynamic (r, -6.0f, 5.0f, 80.0f, false, true);
        r.set (0, "Filtre detecteur auto", autoFilter ? 1.0f : 0.0f);
        r.set (0, "Filtre detecteur frequence", scFreq);
        r.set (0, "Filtre detecteur Q", 1.0f);
        const int chans = jmax (r.p->getTotalNumInputChannels(), r.p->getTotalNumOutputChannels()), n = 48000;
        AudioBuffer<float> io (chans, n);
        // sidechain at -10 dBFS: 10 dB over the -20 dB threshold when the detector is tuned to it,
        // ~-24 dB (below threshold) through a 1 kHz Q 1 detector, which attenuates 5 kHz by ~14 dB
        const float quiet = Decibels::decibelsToGain (-40.0f), loud = Decibels::decibelsToGain (-10.0f);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / 48000.0;
            for (int c = 0; c < chans; ++c)
                io.setSample (c, i, c < 2 ? quiet * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * t)
                                          : loud  * (float) std::sin (2.0 * MathConstants<double>::pi * 5000.0 * t));
        }
        r.run (io);
        return 20.0 * std::log10 (io.getRMSLevel (0, n / 2, n / 2) / (quiet / std::sqrt (2.0)));
    };
    const double autoF = run (true, 1000.0f), manual5k = run (false, 5000.0f), manual1k = run (false, 1000.0f);
    check ("Auto : le detecteur suit la bande (1 kHz) et ignore le 5 kHz du sidechain", std::abs (autoF) < 0.3, db (autoF));
    check ("Manuel 5 kHz : la bande a 1 kHz reagit au 5 kHz du sidechain (plage -6 dB)", std::abs (manual5k + 6.0) < 0.6, db (manual5k));
    check ("Manuel 1 kHz : de nouveau insensible au 5 kHz", std::abs (manual1k) < 0.3, db (manual1k));
}

void testDynamicMigration()
{
    section ("Compatibilite : projet v2 (avant l'interrupteur Dynamique)");
    MemoryBlock state;
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 0, 1);  r.set (0, "Plage dynamique", -7.0f);   // was dynamic in v2
        r.band (1, eq::Bell, 3000, 4, 1);                                       // static band
        r.settle();
        r.p->getStateInformation (state);
    }
    // turn it into a v2 state: no version 3 parameters, stateVersion = 2
    auto outer = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    auto* comp = outer->getChildByName ("IComponent");
    MemoryBlock inner; inner.fromBase64Encoding (comp->getAllSubText());
    auto xml = AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
    xml->setAttribute ("stateVersion", 2);
    for (int b = 0; b < kNumBands; ++b)
        for (auto* id : { "dynon", "atk", "rel", "det", "src" })
            if (auto* e = xml->getChildByAttribute ("id", params::bandId (b, id))) xml->removeChildElement (e, true);
    MemoryBlock v2Inner; AudioProcessor::copyXmlToBinary (*xml, v2Inner);
    comp->deleteAllTextElements(); comp->addTextElement (v2Inner.toBase64Encoding());
    MemoryBlock v2; AudioProcessor::copyXmlToBinary (*outer, v2);

    Rig r (48000, 512);
    r.p->setStateInformation (v2.getData(), (int) v2.getSize());
    r.settle();
    const double on0 = stateValue (*r.p, "b0_dynon"), on1 = stateValue (*r.p, "b1_dynon"), atk0 = stateValue (*r.p, "b0_atk");
    check ("Bande dynamique d'un projet v2 : interrupteur Dynamique active automatiquement", on0 > 0.5, String (on0, 0));
    check ("Bande statique d'un projet v2 : reste statique", on1 < 0.5, String (on1, 0));
    check ("Attaque reprend la valeur d'avant (5 ms)", std::abs (atk0 - 5.0) < 1e-3, String (atk0, 2) + " ms");
}

// --- Presets: factory presets through the host's program interface, user preset files ---
void testPresets()
{
    section ("Presets d'usine (programmes de l'hote) et presets utilisateur");
    {
        Rig r (48000, 512);
        String names;
        for (int i = 0; i < r.p->getNumPrograms(); ++i) names << r.p->getProgramName (i) << (i + 1 < r.p->getNumPrograms() ? ", " : "");
        check ("7 presets d'usine exposes a Ableton", r.p->getNumPrograms() == 7, names);

        r.p->setCurrentProgram (2);   // Basse
        r.settle();
        const double t0 = stateValue (*r.p, "b0_type"), f0 = stateValue (*r.p, "b0_freq"), s0 = stateValue (*r.p, "b0_slope"), u5 = stateValue (*r.p, "b5_used");
        check ("Preset Basse : bande 1 = coupe-bas 30 Hz 24 dB/oct, bandes inutilisees vides",
               (int) t0 == eq::LowCut && std::abs (f0 - 30.0) < 0.01 && (int) s0 == 24.0 && u5 < 0.5,
               "type " + String ((int) t0) + ", " + String (f0, 1) + " Hz, pente " + String ((int) s0));
        const double sub = r.sineGain (12.0, 0.25f, 0.25f, 2.0)[0];
        check ("Preset Basse : l'audio suit (12 Hz fortement coupe)", sub < -20.0, db (sub));

        r.p->setCurrentProgram (1);   // Voix (contains a dynamic band)
        r.settle();
        check ("Preset Voix : bande dynamique de-esser activee (6.5 kHz, plage -6)",
               stateValue (*r.p, "b3_dynon") > 0.5 && std::abs (stateValue (*r.p, "b3_freq") - 6500.0) < 0.5 && std::abs (stateValue (*r.p, "b3_dyn") + 6.0) < 1e-3);

        r.p->setCurrentProgram (0);   // Initialiser
        r.settle();
        const int n = 24000;
        AudioBuffer<float> io (2, n), ref (2, n);
        Random rnd (9);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float v = rnd.nextFloat() - 0.5f; io.setSample (c, i, v); ref.setSample (c, i, v); }
        r.run (io);
        float maxDiff = 0;
        for (int c = 0; c < 2; ++c) for (int i = n / 2; i < n; ++i) maxDiff = jmax (maxDiff, std::abs (io.getSample (c, i) - ref.getSample (c, i)));
        check ("Initialiser : toutes les bandes retirees, sortie identique a l'entree", maxDiff == 0.0f, "ecart " + String (maxDiff));
    }
    {
        // Switching presets while playing must not click (bands crossfade)
        Rig r (48000, 256);
        r.p->setCurrentProgram (5);   // Bus
        r.settle (0.3);
        const double k = clickTest (r, [&] { r.p->setCurrentProgram (6); });   // -> Mastering
        check ("Changement de preset pendant la lecture (Bus -> Mastering) : pas de clic", k < 1.5, String (k, 2));
    }
    {
        const File dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("PrismEQ-preset-test");
        dir.deleteRecursively();
        PresetManager pm (dir);
        XmlElement a ("PARAMS"); a.setAttribute ("x", 1);
        XmlElement b ("PARAMS"); b.setAttribute ("x", 2);
        const bool saved = pm.save ("Voix chaude", a) && pm.save ("Basse ronde", b);
        check ("Presets utilisateur : enregistrement dans un dossier", saved && pm.list().size() == 2, pm.list().joinIntoString (", "));
        check ("Liste triee par nom", pm.list()[0] == "Basse ronde");
        auto loaded = pm.load ("Voix chaude");
        check ("Rechargement identique", loaded != nullptr && loaded->getIntAttribute ("x") == 1);
        check ("Renommer", pm.rename ("Voix chaude", "Voix douce") && pm.exists ("Voix douce") && ! pm.exists ("Voix chaude"));
        check ("Renommer vers un nom existant : refuse", ! pm.rename ("Voix douce", "Basse ronde") && pm.exists ("Voix douce"));
        check ("Nom avec caracteres interdits nettoye", PresetManager::sanitise ("  a/b:c*  ").isNotEmpty() && ! PresetManager::sanitise ("a/b:c*").containsAnyOf ("/:*"),
               PresetManager::sanitise ("  a/b:c*  "));
        check ("Supprimer (vers la corbeille)", pm.remove ("Basse ronde") && ! pm.exists ("Basse ronde") && pm.list().size() == 1);
        dir.deleteRecursively();
    }
}

// --- FIR design for Natural / Linear phase (pure module) ---
double kernelDb (const std::vector<float>& h, double f, double sr)
{
    std::complex<double> acc;
    for (size_t n = 0; n < h.size(); ++n) acc += (double) h[n] * std::polar (1.0, -2.0 * MathConstants<double>::pi * f * (double) n / sr);
    return 20.0 * std::log10 (jmax (std::abs (acc), 1e-12));
}

void testFirDesign()
{
    section ("Conception des filtres FIR (modes Naturel et Lineaire)");
    const double sr = 48000;
    {
        const auto dig = eq::design (eq::Bell, 1000, 6, 1, eq::slopeFromIndex (1), sr);
        double worst = 0;
        for (double f : { 100.0, 500.0, 1000.0, 2000.0 }) worst = jmax (worst, std::abs (eq::analogMagnitudeDb (eq::Bell, 1000, 6, 1, eq::slopeFromIndex (1), f) - eq::magnitudeDb (dig, f, sr)));
        check ("Prototype analogique = filtre numerique loin de Nyquist (< 0.05 dB)", worst < 0.05, db (worst));
        const double cut = eq::analogMagnitudeDb (eq::LowCut, 100, 0, 0.7071, eq::slopeFromIndex (3), 100.0);
        check ("Coupe-bas analogique 24 dB/oct : -3.01 dB a la coupure", std::abs (cut + 3.01) < 0.02, db (cut));
    }
    {
        const auto id = eq::designFir ({}, sr, 8192, true);
        float rest = 0; for (int i = 0; i < 8192; ++i) if (i != 4096) rest = jmax (rest, std::abs (id.ll[(size_t) i]));
        check ("Lineaire sans bande : impulsion unique au centre (latence 4096)", id.latency == 4096 && std::abs (id.ll[4096] - 1.0f) < 1e-4f && rest < 1e-5f,
               "centre " + String (id.ll[4096], 5) + ", reste " + String (rest));
        const auto idn = eq::designFir ({}, sr, 8192, false);
        check ("Naturel sans bande : impulsion a t = 0 (latence 0)", idn.latency == 0 && std::abs (idn.ll[0] - 1.0f) < 1e-4f);
    }
    {
        std::vector<eq::FirBand> bands { { eq::Bell, eq::slopeFromIndex (1), eq::StereoBoth, 1000, 6, 1 }, { eq::LowCut, eq::slopeFromIndex (3), eq::StereoBoth, 80, 0, 0.7071 } };
        const auto k = eq::designFir (bands, sr, 8192, true);
        float asym = 0;
        for (int i = 1; i < 4096; ++i) asym = jmax (asym, std::abs (k.ll[(size_t) (4096 - i)] - k.ll[(size_t) (4096 + i)]));
        check ("Lineaire : reponse impulsionnelle symetrique (phase lineaire)", asym < 1e-5f, "ecart " + String (asym));
        double worst = 0; String where;
        for (double f : { 200.0, 700.0, 1000.0, 3000.0, 10000.0 })
        {
            const double m = kernelDb (k.ll, f, sr), e = eq::analogMagnitudeDb (eq::Bell, 1000, 6, 1, eq::slopeFromIndex (1), f) + eq::analogMagnitudeDb (eq::LowCut, 80, 0, 0.7071, eq::slopeFromIndex (3), f);
            if (std::abs (m - e) > worst) { worst = std::abs (m - e); where = String (f, 0) + " Hz"; }
        }
        check ("Lineaire : amplitude = prototype analogique (< 0.1 dB, 200 Hz - 10 kHz)", worst < 0.1, db (worst) + " a " + where);
        check ("Bandes stereo seulement : pas de termes croises", ! k.cross);
    }
    {
        std::vector<eq::FirBand> ms { { eq::Bell, eq::slopeFromIndex (1), eq::MidOnly, 1000, 6, 1 } };
        const auto k = eq::designFir (ms, sr, 4096, true);
        check ("Bande Mid : termes croises L<->R presents", k.cross);
    }
    {
        // Natural vs zero latency near Nyquist: bell +6 dB at 15 kHz, Q 1, at 44.1 kHz
        const double sr2 = 44100;
        const auto k = eq::designFir ({ { eq::Bell, eq::slopeFromIndex (1), eq::StereoBoth, 15000, 6, 1 } }, sr2, 8192, false);
        const double nat = kernelDb (k.ll, 19000, sr2), ana = eq::analogMagnitudeDb (eq::Bell, 15000, 6, 1, eq::slopeFromIndex (1), 19000);
        const double iir = eq::magnitudeDb (eq::design (eq::Bell, 15000, 6, 1, eq::slopeFromIndex (1), sr2), 19000, sr2);
        check ("Naturel : suit la courbe analogique pres de Nyquist (19 kHz, < 0.3 dB)", std::abs (nat - ana) < 0.3, "naturel " + db (nat) + " / analogique " + db (ana));
        check ("... la ou le mode zero latence s'en ecarte (> 1 dB) : algorithmes vraiment differents", std::abs (iir - ana) > 1.0, "zero latence " + db (iir));
        int peak = 0; for (int i = 1; i < 8192; ++i) if (std::abs (k.ll[(size_t) i]) > std::abs (k.ll[(size_t) peak])) peak = i;
        check ("Naturel : reponse causale, energie au debut (pas de pre-echo)", peak < 8, "pic a l'echantillon " + String (peak));
    }
}

// --- Natural / Linear phase, measured on the hosted VST3 ---
// Phase changes are applied by the plugin's message-thread timer and an audio fade:
// let both run (as they would in a DAW) before measuring.
void setPhaseMode (Rig& r, int mode, int res = 1)
{
    r.param ("Mode de phase")->setValueNotifyingHost (mode / 2.0f);
    r.param ("Resolution phase lineaire")->setValueNotifyingHost (res / 2.0f);
    for (int i = 0; i < 3; ++i)
    {
        r.settle (0.1);
        MessageManager::getInstance()->runDispatchLoopUntil (120);
    }
    r.settle (0.5);
}

// Impulse response of the plugin (after the current settings have settled)
AudioBuffer<float> impulseResponse (Rig& r, int length)
{
    r.settle (0.3);
    AudioBuffer<float> io (2, length);
    io.clear();
    io.setSample (0, 0, 1.0f);
    io.setSample (1, 0, 1.0f);
    r.run (io);
    return io;
}

void testPhaseModes()
{
    section ("Modes de phase sur le VST3 (latence, amplitude, symetrie, bypass, M/S, dynamique)");
    {
        Rig r (48000, 512);
        int lat[3];
        for (int res = 0; res < 3; ++res) { setPhaseMode (r, 2, res); lat[res] = r.p->getLatencySamples(); }
        check ("Lineaire : latence annoncee a l'hote 2048 / 4096 / 8192 selon la resolution", lat[0] == 2048 && lat[1] == 4096 && lat[2] == 8192,
               String (lat[0]) + " / " + String (lat[1]) + " / " + String (lat[2]));
        setPhaseMode (r, 1);
        const int ln = r.p->getLatencySamples();
        setPhaseMode (r, 0);
        check ("Naturel et zero latence : latence 0", ln == 0 && r.p->getLatencySamples() == 0, String (ln) + " / " + String (r.p->getLatencySamples()));
    }
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 6, 1);
        r.band (1, eq::LowCut, 80, 0, 0.7071f, 3);
        setPhaseMode (r, 2);
        double worst = 0; String where;
        for (double f : { 200.0, 700.0, 1000.0, 3000.0, 10000.0 })
        {
            const double m = r.sineGain (f)[0];
            const double e = eq::analogMagnitudeDb (eq::Bell, 1000, 6, 1, eq::slopeFromIndex (1), f) + eq::analogMagnitudeDb (eq::LowCut, 80, 0, 0.7071, eq::slopeFromIndex (3), f);
            if (std::abs (m - e) > worst) { worst = std::abs (m - e); where = String (f, 0) + " Hz : " + db (m) + " / " + db (e); }
        }
        check ("Lineaire : amplitude mesuree = courbe analogique (< 0.2 dB)", worst < 0.2, "pire " + where);

        const int lat = r.p->getLatencySamples();
        auto ir = impulseResponse (r, lat * 2 + 64);
        int peak = 0;
        for (int i = 0; i < ir.getNumSamples(); ++i) if (std::abs (ir.getSample (0, i)) > std::abs (ir.getSample (0, peak))) peak = i;
        float asym = 0;
        for (int k = 1; k < lat; ++k) asym = jmax (asym, std::abs (ir.getSample (0, peak - k) - ir.getSample (0, peak + k)));
        check ("Lineaire : reponse impulsionnelle centree sur la latence et symetrique", peak == lat && asym < 1e-4f,
               "pic a " + String (peak) + " (latence " + String (lat) + "), asymetrie " + String (asym));
    }
    {
        Rig r (48000, 512);
        setPhaseMode (r, 2);
        const int lat = r.p->getLatencySamples();
        auto ir = impulseResponse (r, lat + 256);
        float rest = 0;
        for (int i = 0; i < ir.getNumSamples(); ++i) if (i != lat) rest = jmax (rest, std::abs (ir.getSample (0, i)));
        check ("Lineaire sans bande : signal intact, simplement retarde de la latence", std::abs (ir.getSample (0, lat) - 1.0f) < 1e-3f && rest < 1e-4f,
               "impulsion " + String (ir.getSample (0, lat), 5) + ", reste " + String (rest));

        r.band (0, eq::Bell, 1000, 9, 1);
        r.param ("Bypass")->setValueNotifyingHost (1.0f);
        r.settle (0.3);
        const int n = 24000;
        AudioBuffer<float> io (2, n), ref (2, n);
        Random rnd (21);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float v = rnd.nextFloat() - 0.5f; io.setSample (c, i, v); ref.setSample (c, i, v); }
        r.run (io);
        float maxDiff = 0;
        for (int c = 0; c < 2; ++c) for (int i = lat; i < n; ++i) maxDiff = jmax (maxDiff, std::abs (io.getSample (c, i) - ref.getSample (c, i - lat)));
        check ("Lineaire + bypass : signal direct retarde de la meme latence (aligne, exact)", maxDiff == 0.0f, "ecart " + String (maxDiff));
    }
    {
        Rig r (44100, 512);
        r.band (0, eq::Bell, 15000, 6, 1);
        setPhaseMode (r, 1);
        const double nat = r.sineGain (19000)[0], ana = eq::analogMagnitudeDb (eq::Bell, 15000, 6, 1, eq::slopeFromIndex (1), 19000);
        check ("Naturel : 19 kHz suit la courbe analogique (< 0.3 dB)", std::abs (nat - ana) < 0.3, db (nat) + " / " + db (ana));
        auto ir = impulseResponse (r, 4096);
        int peak = 0;
        for (int i = 0; i < ir.getNumSamples(); ++i) if (std::abs (ir.getSample (0, i)) > std::abs (ir.getSample (0, peak))) peak = i;
        check ("Naturel : aucune latence, pas de pre-echo (energie des le debut)", peak < 8, "pic a " + String (peak));
        setPhaseMode (r, 0);
        const double zl = r.sineGain (19000)[0];
        check ("Retour en zero latence : courbe numerique classique (differente pres de Nyquist)", std::abs (zl - ana) > 1.0, db (zl));
    }
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 6, 1, 1, eq::MidOnly);
        r.band (1, eq::Bell, 1000, -12, 1, 1, eq::SideOnly);
        setPhaseMode (r, 2);
        const auto g = r.sineGain (1000);
        const auto side = r.sineGain (1000, 0.25f, -0.25f);
        check ("Lineaire M/S : signal centre -> +6 dB (Mid) ; signal Side -> -12 dB (Side)",
               std::abs (g[0] - 6) < 0.1 && std::abs (g[1] - 6) < 0.1 && std::abs (side[0] + 12) < 0.1 && std::abs (side[1] + 12) < 0.1,
               "centre " + db (g[0]) + " / side " + db (side[0]));
    }
    {
        Rig r (48000, 512);
        setupDynamic (r, -12.0f);
        setPhaseMode (r, 2);
        const double low = r.sineGain (1000, 0.01f, 0.01f)[0], high = r.sineGain (1000, 0.7f, 0.7f)[0];
        check ("Lineaire : bande dynamique toujours active (0 dB sous le seuil, -12 dB au-dessus)", std::abs (low) < 0.3 && std::abs (high + 12) < 1.0,
               db (low) + " / " + db (high));
    }
    {
        // Switching mode while playing: fade out / switch / (wait for the latency) / fade in, no click
        const char* names[] = { "zero latence", "naturel", "lineaire" };
        const std::pair<int, int> moves[] = { { 0, 2 }, { 2, 0 }, { 0, 1 }, { 1, 2 } };
        for (auto [from, to] : moves)
        {
            Rig r (48000, 256);
            r.band (0, eq::Bell, 1000, 6, 1);
            setPhaseMode (r, from);
            const int n = 48000;
            AudioBuffer<float> io (2, n);
            for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) io.setSample (c, i, 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / 48000.0));
            MidiBuffer midi;
            const int at = 12032;
            for (int s = 0; s < n; s += 256)
            {
                if (s == at)
                {
                    r.param ("Mode de phase")->setValueNotifyingHost (to / 2.0f);
                    MessageManager::getInstance()->runDispatchLoopUntil (150);
                }
                AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, s, jmin (256, n - s));
                r.p->processBlock (view, midi);
            }
            const double k = clickRatio (io, 0, at - 480, n - 1, 2.0 * MathConstants<double>::pi * 1000.0 / 48000.0);
            check ("Passage " + String (names[from]) + " -> " + names[to] + " pendant la lecture : pas de clic", k < 1.5, String (k, 2));
        }
    }
}

String PrismTypeShort (int t)
{
    switch (t) { case eq::Bell: return "Cloche"; case eq::LowShelf: return "ShelfG"; case eq::HighShelf: return "ShelfA"; default: return "T" + String (t); }
}

// --- EQ Sketch: drawn curve -> bands (pure module) ---
void testSketch()
{
    section ("EQ Sketch (dessin -> bandes)");
    using G = eq::SketchGrid;
    auto target = [] (auto fn) { std::vector<double> t ((size_t) G::size); for (int i = 0; i < G::size; ++i) t[(size_t) i] = fn (G::freqAt (i)); return t; };
    auto errors = [] (const std::vector<double>& t, const std::vector<eq::SketchBand>& b)
    {
        double maxE = 0, sum2 = 0;
        for (int i = 0; i < G::size; ++i)
        {
            const double e = std::abs (eq::sketchResponseDb (b, G::freqAt (i)) - t[(size_t) i]);
            maxE = jmax (maxE, e); sum2 += e * e;
        }
        return std::make_pair (maxE, std::sqrt (sum2 / G::size));
    };
    auto describe = [] (const std::vector<eq::SketchBand>& b)
    {
        String s; s << (int) b.size() << " bande(s) :";
        for (auto& x : b) s << " [" << PrismTypeShort (x.type) << " " << String (x.freq, 0) << " Hz " << String (x.gainDb, 1) << " dB Q" << String (x.q, 2) << "]";
        return s;
    };

    struct Case { const char* name; std::vector<double> t; int maxBands; double maxErr; };
    const std::vector<Case> cases {
        { "Bosse +6 dB a 1 kHz (1 octave)", target ([] (double f) { const double x = std::log2 (f / 1000.0); return 6.0 * std::exp (-x * x / (2 * 0.5 * 0.5)); }), 3, 1.0 },
        { "Graves +4 dB (shelf a 200 Hz)", target ([] (double f) { return eq::analogMagnitudeDb (eq::LowShelf, 200, 4, 0.71, eq::slopeFromIndex (1), f); }), 2, 0.7 },
        { "Pente +2 dB/octave (bornee a +/-10)", target ([] (double f) { return jlimit (-10.0, 10.0, 2.0 * std::log2 (f / 1000.0)); }), 8, 1.5 },
        { "Combinaison : +5 a 300 Hz, -4 a 3 kHz, aigus +3",
          target ([] (double f) { const double a = std::log2 (f / 300.0), b = std::log2 (f / 3000.0);
                                  return 5.0 * std::exp (-a * a / 0.18) - 4.0 * std::exp (-b * b / 0.12) + eq::analogMagnitudeDb (eq::HighShelf, 9000, 3, 0.71, eq::slopeFromIndex (1), f); }), 8, 1.0 },
    };
    for (auto& c : cases)
    {
        const auto b = eq::fitSketch (c.t, 12);
        const auto [maxE, rms] = errors (c.t, b);
        check (String (c.name) + " : <= " + String (c.maxBands) + " bandes, ecart max < " + String (c.maxErr, 1) + " dB",
               (int) b.size() <= c.maxBands && maxE < c.maxErr, "ecart max " + String (maxE, 2) + " dB, rms " + String (rms, 2) + " ; " + describe (b));
    }
    {
        const auto b = eq::fitSketch (std::vector<double> ((size_t) G::size, 0.0), 12);
        check ("Dessin plat : aucune bande", b.empty(), String ((int) b.size()));
    }
    {
        // a shaky hand: the bump with +/-1 dB of random jitter on every point
        Random rnd (12);
        auto t = target ([] (double f) { const double x = std::log2 (f / 1000.0); return 6.0 * std::exp (-x * x / (2 * 0.5 * 0.5)); });
        for (auto& v : t) v += rnd.nextDouble() * 2.0 - 1.0;
        const auto b = eq::fitSketch (t, 12);
        double maxQ = 0, maxG = 0;
        for (auto& x : b) { maxQ = jmax (maxQ, x.q); maxG = jmax (maxG, std::abs (x.gainDb)); }
        check ("Dessin tremble (+/-1 dB) : pas d'avalanche de bandes ni de pics etroits (<= 5 bandes, Q <= 6, gain <= 9 dB)",
               b.size() <= 5 && maxQ <= 6.0 && maxG <= 9.0, describe (b));
    }
}

// --- EQ Match: long-term spectra of noise, one of them through a known EQ ---
void testMatch()
{
    section ("EQ Match (spectres moyens, correction, bandes proposees)");
    using G = eq::SketchGrid;
    const double sr = 48000;
    // 5 s of white noise for the source; the reference is the SAME kind of noise through a known EQ
    auto learn = [sr] (eq::SpectrumAverager& avg, const std::vector<eq::Cascade>& eqs, int seed)
    {
        Random rnd (seed);
        std::vector<std::array<std::array<double, 2>, eq::maxSections>> z (eqs.size());
        for (auto& zz : z) for (auto& s : zz) s = { 0.0, 0.0 };
        std::vector<float> block (1024);
        for (int pos = 0; pos < (int) (sr * 5); pos += 1024)
        {
            for (auto& v : block)
            {
                double x = rnd.nextDouble() - 0.5;
                for (size_t e = 0; e < eqs.size(); ++e)
                {
                    double zs[eq::maxSections][2];
                    for (int s = 0; s < eq::maxSections; ++s) { zs[s][0] = z[e][(size_t) s][0]; zs[s][1] = z[e][(size_t) s][1]; }
                    x = eq::run (eqs[e], zs, x);
                    for (int s = 0; s < eq::maxSections; ++s) { z[e][(size_t) s][0] = zs[s][0]; z[e][(size_t) s][1] = zs[s][1]; }
                }
                v = (float) x;
            }
            avg.push (block.data(), (int) block.size());
        }
    };
    {
        eq::SpectrumAverager a, b;
        learn (a, {}, 1); learn (b, {}, 2);
        const auto c = eq::matchCorrection (a.gridDb (sr), b.gridDb (sr), 1.0);
        double worst = 0; for (auto v : c) worst = jmax (worst, std::abs (v));
        const auto bands = eq::fitSketch (c, 6);
        check ("Meme bruit en reference et en source : correction ~0 (< 1 dB), aucune bande", worst < 1.0 && bands.empty(),
               "ecart max " + db (worst) + ", " + String ((int) bands.size()) + " bande(s), " + String (a.seconds (sr), 1) + " s analysees");
    }
    {
        const auto bell = eq::design (eq::Bell, 1000, 6, 1, eq::slopeFromIndex (1), sr), shelf = eq::design (eq::HighShelf, 5000, -4, 0.71, eq::slopeFromIndex (1), sr);
        eq::SpectrumAverager ref, src;
        learn (ref, { bell, shelf }, 3); learn (src, {}, 4);
        const auto c = eq::matchCorrection (ref.gridDb (sr), src.gridDb (sr), 1.0);
        // expected: the reference EQ curve minus its weighted average (level is not matched)
        std::vector<double> exp ((size_t) G::size);
        double sw = 0, swd = 0;
        for (int i = 0; i < G::size; ++i)
        {
            const double f = G::freqAt (i);
            exp[(size_t) i] = eq::magnitudeDb (bell, f, sr) + eq::magnitudeDb (shelf, f, sr);
            if (f >= 40 && f <= 16000) { sw += 1; swd += exp[(size_t) i]; }
        }
        double worst = 0; String where;
        for (int i = 0; i < G::size; ++i)
        {
            const double f = G::freqAt (i);
            if (f < 60 || f > 14000) continue;
            const double e = std::abs (c[(size_t) i] - (exp[(size_t) i] - swd / sw));
            if (e > worst) { worst = e; where = String (f, 0) + " Hz"; }
        }
        check ("Reference = bruit + Cloche +6 dB a 1 kHz + Shelf -4 dB a 5 kHz : correction retrouvee (< 1.5 dB, 60 Hz - 14 kHz)",
               worst < 1.5, "ecart max " + db (worst) + " a " + where);
        const auto bands = eq::fitSketch (c, 6);
        bool bump = false, cut = false;
        for (auto& b : bands)
        {
            bump = bump || (b.type == eq::Bell && std::abs (std::log2 (b.freq / 1000.0)) < 0.5 && b.gainDb > 3.0);
            cut  = cut  || (b.freq > 2500.0 && b.gainDb < -1.5);
        }
        check ("Bandes proposees : une bosse vers 1 kHz et une baisse dans les aigus, <= 6 bandes", bump && cut && bands.size() <= 6,
               String ((int) bands.size()) + " bande(s)");
        const auto half = eq::matchCorrection (ref.gridDb (sr), src.gridDb (sr), 0.5);
        const int i1k = (int) std::round (G::indexOf (1000.0));
        check ("Intensite 50 % : correction divisee par deux", std::abs (half[(size_t) i1k] - 0.5 * c[(size_t) i1k]) < 0.05,
               db (half[(size_t) i1k]) + " / " + db (c[(size_t) i1k]));
    }
    {
        // very deep difference: limited to 12 dB
        const auto notch = eq::design (eq::Bell, 2000, -30, 2, eq::slopeFromIndex (1), sr);
        eq::SpectrumAverager ref, src;
        learn (ref, { notch }, 5); learn (src, {}, 6);
        const auto c = eq::matchCorrection (ref.gridDb (sr), src.gridDb (sr), 1.0);
        double minV = 0; for (auto v : c) minV = jmin (minV, v);
        check ("Ecart extreme (-30 dB) : correction plafonnee a 12 dB", minV >= -12.0001, db (minV));
    }
}

// Amplitude of one frequency in a signal segment (single-bin DFT)
double toneAmp (const float* x, int n, double f, double sr)
{
    std::complex<double> acc;
    for (int i = 0; i < n; ++i) acc += (double) x[i] * std::polar (1.0, -2.0 * MathConstants<double>::pi * f * i / sr);
    return 2.0 * std::abs (acc) / n;
}

// --- Spectral dynamics module, synthetic signals ---
void testSpectralModule()
{
    section ("Spectral dynamics (module) : reconstruction, selectivite, sidechain");
    const double sr = 48000;
    using SD = eq::SpectralDynamics;
    auto bandAt = [] (double f, double q, double range, double thr)
    {
        std::array<SD::Band, SD::maxBands> b {};
        b[0].active = true; b[0].type = eq::Bell; b[0].freq = f; b[0].q = q;
        b[0].rangeDb = range; b[0].thresholdDb = thr; b[0].attackMs = 5; b[0].releaseMs = 80;
        return b;
    };
    // runs `seconds` of a two-channel signal (and optional sidechain) through the module
    auto run = [sr] (SD& sd, const std::array<SD::Band, SD::maxBands>& bands, std::function<float (int)> main, std::function<float (int)> sc, double seconds)
    {
        const int n = (int) (sr * seconds);
        std::vector<float> l ((size_t) n), r ((size_t) n), s ((size_t) n);
        for (int i = 0; i < n; ++i) { l[(size_t) i] = r[(size_t) i] = main (i); s[(size_t) i] = sc ? sc (i) : 0.0f; }
        for (int p = 0; p < n; p += 512)
        {
            const int len = jmin (512, n - p);
            sd.process (l.data() + p, r.data() + p, sc ? s.data() + p : nullptr, sc ? s.data() + p : nullptr, len, bands);
        }
        return l;
    };
    auto sine = [sr] (double f, double dbfs) { const double a = std::pow (10.0, dbfs / 20.0); return [=] (int i) { return (float) (a * std::sin (2.0 * MathConstants<double>::pi * f * i / sr)); }; };
    auto gainAt = [sr] (const std::vector<float>& out, double f, double dbfs)
    {
        const int n = (int) out.size(), seg = (int) sr;   // last second
        return 20.0 * std::log10 (toneAmp (out.data() + n - seg, seg, f, sr) / std::pow (10.0, dbfs / 20.0));
    };

    {
        SD sd; sd.prepare (sr);
        Random rnd (3);
        std::vector<float> in ((size_t) sr);
        for (auto& v : in) v = (rnd.nextFloat() - 0.5f) * 0.1f;   // quiet noise: below a 0 dBFS threshold
        auto out = run (sd, bandAt (1000, 1, -12, 0.0), [&] (int i) { return in[(size_t) i]; }, nullptr, 1.0);
        float maxErr = 0;
        for (int i = SD::latency(); i < (int) in.size(); ++i) maxErr = jmax (maxErr, std::abs (out[(size_t) i] - in[(size_t) (i - SD::latency())]));
        check ("Sous le seuil : sortie = entree retardee de " + String (SD::latency()) + " echantillons (reconstruction parfaite)", maxErr < 1e-4f, "ecart " + String (maxErr));
    }
    {
        // the key property: a loud tone above the threshold is reduced, a quiet neighbour in the same band is not
        SD sd; sd.prepare (sr);
        auto two = [s1 = sine (1000, -6), s2 = sine (1300, -40)] (int i) { return s1 (i) + s2 (i); };
        auto out = run (sd, bandAt (1150, 0.7, -12, -30), two, nullptr, 2.0);
        const double loud = gainAt (out, 1000, -6), quiet = gainAt (out, 1300, -40);
        check ("Meme bande : 1 kHz fort (-6 dBFS) reduit de ~12 dB", std::abs (loud + 12.0) < 1.5, db (loud));
        check ("Meme bande : 1.3 kHz faible (-40 dBFS) presque intact (< 1.5 dB)", std::abs (quiet) < 1.5, db (quiet));
    }
    {
        SD sd; sd.prepare (sr);
        auto out = run (sd, bandAt (1000, 1, -12, -30), sine (8000, -6), nullptr, 2.0);
        const double g = gainAt (out, 8000, -6);
        check ("Hors de la bande (8 kHz fort, bande a 1 kHz) : intact", std::abs (g) < 0.5, db (g));
    }
    {
        SD sd; sd.prepare (sr);
        auto b = bandAt (1000, 1, -12, -30);
        b[0].external = true;
        auto out = run (sd, b, sine (1000, -40), sine (1000, -6), 2.0);
        const double g = gainAt (out, 1000, -40);
        check ("Sidechain : 1 kHz faible de la piste reduit par le 1 kHz fort du sidechain", std::abs (g + 12.0) < 1.5, db (g));
    }
    {
        SD sd; sd.prepare (sr);
        auto out = run (sd, bandAt (1000, 1, 6, -30), sine (1000, -12), nullptr, 2.0);
        const double g = gainAt (out, 1000, -12);
        check ("Plage positive : frequence au-dessus du seuil augmentee (+6 dB)", std::abs (g - 6.0) < 1.5, db (g));
    }
    {
        SD a, b; a.prepare (sr); b.prepare (sr);
        auto full = bandAt (1000, 1, -20, -30), half = full;
        half[0].intensity = 0.5;
        const double g1 = gainAt (run (a, full, sine (1000, -6), nullptr, 2.0), 1000, -6);
        const double g2 = gainAt (run (b, half, sine (1000, -6), nullptr, 2.0), 1000, -6);
        check ("Intensite : 100 % -> plage atteinte (-20), 50 % -> moitie du depassement (-12)", std::abs (g1 + 20.0) < 1.5 && std::abs (g2 + 12.0) < 1.5,
               db (g1) + " / " + db (g2));
    }
}

// --- Character module (coloration of the EQ correction), synthetic signals ---
void testCharacterModule()
{
    section ("Modes Character (module) : propre, harmoniques, niveau, repliement, continu, bascule");
    const double sr = 48000;
    using CH = eq::Character;
    // ref = sine of `amp`; processed = ref * `boost` (what a bell centred on the tone does): correction = ref * (boost - 1)
    struct Out { std::vector<float> ref, out; };
    auto run = [sr] (int mode, double f, double amp, double boost, double seconds, int switchAt = -1, int modeBefore = 0)
    {
        CH c; c.prepare (sr, 512);
        const int n = (int) (sr * seconds);
        Out o { std::vector<float> ((size_t) n), std::vector<float> ((size_t) n) };
        for (int i = 0; i < n; ++i)
        {
            o.ref[(size_t) i] = (float) (amp * std::sin (2.0 * MathConstants<double>::pi * f * i / sr));
            o.out[(size_t) i] = (float) (o.ref[(size_t) i] * boost);
        }
        for (int p = 0; p < n; p += 512)
            c.process (o.out.data() + p, nullptr, o.ref.data() + p, nullptr, jmin (512, n - p), (switchAt >= 0 && p < switchAt) ? modeBefore : mode);
        return o;
    };
    // level of a frequency relative to the fundamental of the output (last second)
    auto rel = [sr] (const Out& o, double f, double fund)
    {
        const int n = (int) o.out.size(), seg = (int) sr;
        return 20.0 * std::log10 (jmax (1e-12, toneAmp (o.out.data() + n - seg, seg, f, sr)) / toneAmp (o.out.data() + n - seg, seg, fund, sr));
    };

    {
        auto o = run (CH::Clean, 1000, 0.5, 2.0, 0.5);
        bool same = true;
        for (size_t i = 0; i < o.out.size(); ++i) same = same && o.out[i] == o.ref[i] * 2.0f;
        check ("Propre : signal strictement inchange", same);
    }
    {
        auto o = run (CH::Warm, 1000, 0.5, 1.0, 0.5);   // EQ that does nothing
        float maxDiff = 0;
        for (size_t i = 0; i < o.out.size(); ++i) maxDiff = jmax (maxDiff, std::abs (o.out[i] - o.ref[i]));
        check ("Chaud sur un EQ neutre : aucune coloration (rien a colorer)", maxDiff < 1e-6f, "ecart " + String (maxDiff));
    }
    double gentleH3 = 0, warmH2 = 0;
    {
        auto o = run (CH::Gentle, 1000, 0.5, 2.0, 2.0);   // -6 dBFS tone, +6 dB boost
        gentleH3 = rel (o, 3000, 1000);
        const double h2 = rel (o, 2000, 1000);
        check ("Doux (-6 dBFS, +6 dB) : harmonique 3 legere (entre -55 et -30 dB)", gentleH3 > -55 && gentleH3 < -30, db (gentleH3));
        check ("Doux : pas d'harmonique paire (H2 < -90 dB)", h2 < -90, db (h2));
    }
    {
        auto o = run (CH::Warm, 1000, 0.5, 2.0, 2.0);
        warmH2 = rel (o, 2000, 1000);
        const double h3 = rel (o, 3000, 1000);
        check ("Chaud : harmonique 2 presente (entre -50 et -20 dB)", warmH2 > -50 && warmH2 < -20, db (warmH2));
        check ("Chaud : plus d'harmonique 3 que Doux", h3 > gentleH3 + 3, db (h3) + " vs " + db (gentleH3));
        const int n = (int) o.out.size(), seg = (int) sr;
        double mean = 0; for (int i = n - seg; i < n; ++i) mean += o.out[(size_t) i];
        mean /= seg;
        check ("Chaud : pas de composante continue ajoutee", std::abs (mean) < 1e-4, String (mean, 6));
        const double fund = 20.0 * std::log10 (toneAmp (o.out.data() + n - seg, seg, 1000, sr) / 1.0);
        check ("Chaud a 0 dBFS crete : legere compression de la correction (< 1 dB, comme en analogique)", std::abs (fund) < 1.0, db (fund));
    }
    {
        auto o = run (CH::Warm, 1000, 0.5 * std::pow (10.0, -24.0 / 20.0), 2.0, 2.0);   // 24 dB quieter
        const double h2 = rel (o, 2000, 1000);
        check ("Chaud a -30 dBFS : coloration bien plus faible qu'a -6 dBFS (> 18 dB de moins)", h2 < warmH2 - 18, db (h2) + " vs " + db (warmH2));
        const int n = (int) o.out.size(), seg = (int) sr;
        const double fund = 20.0 * std::log10 (toneAmp (o.out.data() + n - seg, seg, 1000, sr) / (2.0 * 0.5 * std::pow (10.0, -24.0 / 20.0)));
        check ("Chaud a -30 dBFS : correction intacte (< 0.05 dB)", std::abs (fund) < 0.05, db (fund));
    }
    {
        // 10 kHz: harmonics above Nyquist must not fold back into the audio band
        auto o = run (CH::Warm, 10000, 0.5, 2.0, 2.0);
        const double h2 = rel (o, 20000, 10000), alias3 = rel (o, 48000 - 30000, 10000), alias4 = rel (o, 48000 - 40000, 10000);
        check ("Chaud a 10 kHz : repliement (18 et 8 kHz) au moins 30 dB sous l'harmonique 2 (20 kHz)", jmax (alias3, alias4) < h2 - 30,
               "H2 " + db (h2) + " / replis " + db (alias3) + ", " + db (alias4));
    }
    {
        const int at = 24064;
        auto o = run (CH::Warm, 1000, 0.25, 2.0, 1.0, at, CH::Clean);
        AudioBuffer<float> b (1, (int) o.out.size());
        b.copyFrom (0, 0, o.out.data(), (int) o.out.size());
        const double k = clickRatio (b, 0, at - 480, at + 4800, 2.0 * MathConstants<double>::pi * 1000.0 / sr);
        check ("Bascule Propre -> Chaud pendant la lecture : pas de clic", k < 1.5, String (k, 2));
    }
}

// --- Character on the hosted VST3 ---
void testCharacterHosted()
{
    section ("Modes Character sur le VST3 (EQ neutre, Cloche +6 dB, alignement en phase lineaire)");
    auto setChar = [] (Rig& r, int m) { r.param ("Caractere")->setValueNotifyingHost ((float) m / 2.0f); };
    // 1 kHz at -12 dBFS for 2 s; returns fundamental gain (dB) and H2 / H3 relative to it
    auto measure = [] (Rig& r, double& fund, double& h2, double& h3)
    {
        const int n = (int) (r.sr * 2.0), seg = (int) r.sr;
        AudioBuffer<float> io (2, n);
        for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) io.setSample (c, i, 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / r.sr));
        r.run (io);
        const float* x = io.getReadPointer (0) + n - seg;
        const double f = toneAmp (x, seg, 1000, r.sr);
        fund = 20.0 * std::log10 (f / 0.25);
        h2 = 20.0 * std::log10 (jmax (1e-12, toneAmp (x, seg, 2000, r.sr)) / f);
        h3 = 20.0 * std::log10 (jmax (1e-12, toneAmp (x, seg, 3000, r.sr)) / f);
    };
    {
        Rig r (48000, 512);
        setChar (r, 2);
        r.settle (0.2);
        const int n = 24000;
        AudioBuffer<float> io (2, n), ref (2, n);
        Random rnd (5);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float v = rnd.nextFloat() - 0.5f; io.setSample (c, i, v); ref.setSample (c, i, v); }
        r.run (io);
        float maxDiff = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) maxDiff = jmax (maxDiff, std::abs (io.getSample (c, i) - ref.getSample (c, i)));
        check ("Chaud sans aucune bande : son strictement inchange", maxDiff < 1e-6f, "ecart " + String (maxDiff));
    }
    double h2Zero = 0;
    {
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 6, 1);
        double f, h2, h3;
        measure (r, f, h2, h3);
        check ("Propre (defaut) : Cloche +6 dB sans harmoniques", h2 < -100 && h3 < -100, db (h2) + " / " + db (h3));
        setChar (r, 2);
        measure (r, f, h2, h3);
        h2Zero = h2;
        check ("Chaud : harmonique 2 ajoutee (entre -60 et -25 dB)", h2 > -60 && h2 < -25, db (h2));
        check ("Chaud : gain de la Cloche respecte (+6 dB a 0.3 dB pres)", std::abs (f - 6.0) < 0.3, db (f));
        check ("Chaud : aucune latence ajoutee", r.p->getLatencySamples() == 0, String (r.p->getLatencySamples()));
        setChar (r, 1);
        measure (r, f, h2, h3);
        check ("Doux : harmonique 3 seulement (H2 < -90 dB, H3 entre -80 et -35 dB)", h2 < -90 && h3 > -80 && h3 < -35, db (h2) + " / " + db (h3));
    }
    {
        // in linear phase the reference must be delayed exactly like the sound, or everything would be "corrected"
        Rig r (48000, 512);
        r.band (0, eq::Bell, 1000, 6, 1);
        setChar (r, 2);
        setPhaseMode (r, 2);
        double f, h2, h3;
        measure (r, f, h2, h3);
        check ("Chaud + phase lineaire : meme coloration qu'en zero latence (a 3 dB pres)", std::abs (h2 - h2Zero) < 3.0, db (h2) + " vs " + db (h2Zero));
        check ("Chaud + phase lineaire : gain +6 dB respecte, latence inchangee (4096)", std::abs (f - 6.0) < 0.3 && r.p->getLatencySamples() == 4096,
               db (f) + ", " + String (r.p->getLatencySamples()));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1000, 6, 1);
        r.settle (0.2);
        const double k = clickTest (r, [&] { setChar (r, 2); });
        check ("Passage en Chaud pendant la lecture : pas de clic", k < 1.5, String (k, 2));
    }
}

// --- Spectral dynamics on the hosted VST3 ---
void testSpectralHosted()
{
    section ("Spectral dynamics sur le VST3 (latence, selectivite vs dynamique classique, bypass, bascule)");
    // let the plugin publish the engine change (message thread), then settle the audio
    auto apply = [] (Rig& r) { for (int i = 0; i < 3; ++i) { r.settle (0.1); MessageManager::getInstance()->runDispatchLoopUntil (120); } r.settle (0.5); };
    auto twoTone = [] (Rig& r, double& loud, double& quiet)
    {
        const int n = (int) (r.sr * 2.0);
        AudioBuffer<float> io (2, n);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / r.sr;
            const float v = (float) (0.5 * std::sin (2.0 * MathConstants<double>::pi * 1000.0 * t) + 0.01 * std::sin (2.0 * MathConstants<double>::pi * 1300.0 * t));
            io.setSample (0, i, v); io.setSample (1, i, v);
        }
        r.run (io);
        const int seg = (int) r.sr;
        loud  = 20.0 * std::log10 (toneAmp (io.getReadPointer (0) + n - seg, seg, 1000.0, r.sr) / 0.5);
        quiet = 20.0 * std::log10 (toneAmp (io.getReadPointer (0) + n - seg, seg, 1300.0, r.sr) / 0.01);
    };
    auto setup = [] (Rig& r, int detection)
    {
        r.band (0, eq::Bell, 1150, 0, 0.7f);
        r.set (0, "Dynamique", 1.0f); r.set (0, "Plage dynamique", -12.0f); r.set (0, "Seuil", -30.0f);
        r.set (0, "Detection", (float) detection);
    };
    {
        Rig r (48000, 512);
        setup (r, 2);
        apply (r);
        const int lat = r.p->getLatencySamples();
        double loud, quiet; twoTone (r, loud, quiet);
        check ("Bande spectrale : latence annoncee " + String (eq::SpectralDynamics::latency()) + " echantillons", lat == eq::SpectralDynamics::latency(), String (lat));
        check ("Spectral : 1 kHz fort reduit (~-12 dB), 1.3 kHz faible de la meme bande intact",
               std::abs (loud + 12.0) < 1.5 && std::abs (quiet) < 1.5, "fort " + db (loud) + " / faible " + db (quiet));
        setPhaseMode (r, 2);
        check ("Spectral + phase lineaire : latences additionnees (4096 + 2048)", r.p->getLatencySamples() == 4096 + eq::SpectralDynamics::latency(),
               String (r.p->getLatencySamples()));
    }
    {
        Rig r (48000, 512);
        setup (r, 0);   // classic (whole-band) dynamics, for comparison
        apply (r);
        double loud, quiet; twoTone (r, loud, quiet);
        check ("Dynamique classique (comparaison) : toute la bande baisse, le faible aussi", loud < -8.0 && quiet < -8.0,
               "fort " + db (loud) + " / faible " + db (quiet));
        check ("... et aucune latence ajoutee", r.p->getLatencySamples() == 0, String (r.p->getLatencySamples()));
    }
    {
        Rig r (48000, 512);
        setup (r, 2);
        apply (r);
        const int lat = r.p->getLatencySamples();
        r.param ("Bypass")->setValueNotifyingHost (1.0f);
        r.settle (0.3);
        const int n = 24000;
        AudioBuffer<float> io (2, n), ref (2, n);
        Random rnd (31);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float v = rnd.nextFloat() - 0.5f; io.setSample (c, i, v); ref.setSample (c, i, v); }
        r.run (io);
        float maxDiff = 0;
        for (int c = 0; c < 2; ++c) for (int i = lat; i < n; ++i) maxDiff = jmax (maxDiff, std::abs (io.getSample (c, i) - ref.getSample (c, i - lat)));
        check ("Spectral + bypass : signal direct retarde de la meme latence (exact)", maxDiff == 0.0f, "ecart " + String (maxDiff));
    }
    {
        // turning spectral detection on while playing: fade / wait for the latency / fade in, no click
        Rig r (48000, 256);
        r.band (0, eq::Bell, 1150, 3, 0.7f);
        r.set (0, "Dynamique", 1.0f); r.set (0, "Plage dynamique", -6.0f); r.set (0, "Seuil", -60.0f);
        r.settle (0.3);
        const int n = 48000;
        AudioBuffer<float> io (2, n);
        for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) io.setSample (c, i, 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / 48000.0));
        MidiBuffer midi;
        const int at = 12032;
        for (int s = 0; s < n; s += 256)
        {
            if (s == at) { r.set (0, "Detection", 2.0f); MessageManager::getInstance()->runDispatchLoopUntil (150); }
            AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, s, jmin (256, n - s));
            r.p->processBlock (view, midi);
        }
        const double k = clickRatio (io, 0, at - 480, n - 1, 2.0 * MathConstants<double>::pi * 1000.0 / 48000.0);
        check ("Activation du mode spectral pendant la lecture : pas de clic", k < 1.5, String (k, 2));
    }
}

// --- CPU: time to process 10 s of stereo audio with a heavy setup, as % of real time ---
void testCpu()
{
    section ("Consommation CPU (24 bandes, dont 8 dynamiques et 4 en M/S, 10 s de son)");
    auto measure = [] (int phaseMode, double steep = 0.0)
    {
        Rig r (48000, 512);
        for (int b = 0; b < 24; ++b)
        {
            const float f = 40.0f * std::pow (400.0f, b / 23.0f);
            const int type = b == 0 ? eq::LowCut : b == 23 ? eq::HighCut : (b % 5 == 0 ? eq::HighShelf : eq::Bell);
            r.band (b, type, f, b % 2 == 0 ? 3.0f : -3.0f, 1.2f, eq::isCut (type) ? 3 : 1, b % 6 == 1 ? eq::MidOnly : eq::StereoBoth);
            if (steep > 0.0) r.param ("Bande " + String (b + 1) + " Pente")->setValueNotifyingHost ((float) eq::slopeToNorm (steep));
            if (b % 3 == 1) { r.set (b, "Dynamique", 1.0f); r.set (b, "Plage dynamique", -6.0f); r.set (b, "Seuil", -30.0f); }
        }
        if (phaseMode != 0) setPhaseMode (r, phaseMode, 1);
        r.settle (0.5);
        const int n = 48000 * 10;
        AudioBuffer<float> io (2, n);
        Random rnd (4);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) io.setSample (c, i, (rnd.nextFloat() - 0.5f) * 0.5f);
        const double t0 = Time::getMillisecondCounterHiRes();
        r.run (io);
        const double ms = Time::getMillisecondCounterHiRes() - t0;
        return 100.0 * ms / 10000.0;   // % of one core in real time
    };
    const double zl = measure (0), nat = measure (1), lin = measure (2);
    check ("Zero latence : < 10 % d'un coeur", zl < 10.0, String (zl, 2) + " %");
    const double worst = measure (0, 93.0);
    check ("Zero latence, pire cas : les 24 bandes a 93 dB/oct, < 25 % d'un coeur", worst < 25.0, String (worst, 2) + " %");
    check ("Naturelle : < 40 % d'un coeur", nat < 40.0, String (nat, 2) + " %");
    check ("Lineaire (moyenne) : < 40 % d'un coeur", lin < 40.0, String (lin, 2) + " %");
}

// --- Flat Tilt and Brickwall (measured on the hosted VST3) ---
void testFlatTiltBrickwall()
{
    section ("Tilt plat et pente Brickwall");
    {
        // Flat tilt +10 dB over 20 Hz - 20 kHz = +1 dB/octave, 0 dB at the 1 kHz pivot
        Rig r (48000, 512);
        r.band (0, eq::FlatTilt, 1000, 10.0f, 1.0f);
        r.settle();
        double worst = 0; String where;
        for (double f : { 40.0, 100.0, 250.0, 1000.0, 4000.0, 10000.0, 16000.0 })
        {
            const double m = r.sineGain (f)[0], e = std::log2 (f / 1000.0);
            if (std::abs (m - e) > worst) { worst = std::abs (m - e); where = String (f, 0) + " Hz : " + db (m) + " / " + db (e); }
        }
        check ("Tilt plat +10 dB : droite de 1 dB/octave passant par 0 dB a 1 kHz (< 0.35 dB, 40 Hz - 16 kHz)", worst < 0.35, "pire " + where);
        setPhaseMode (r, 2);
        double worstLin = 0;
        for (double f : { 100.0, 1000.0, 10000.0 }) worstLin = jmax (worstLin, std::abs (r.sineGain (f)[0] - std::log2 (f / 1000.0)));
        check ("Tilt plat en phase lineaire : meme droite (< 0.35 dB)", worstLin < 0.35, db (worstLin));
    }
    {
        Rig r (48000, 512);
        r.band (0, eq::HighCut, 1000, 0, 0.7071f, eq::kBrickwall);
        setPhaseMode (r, 2, 2);
        const double pass = r.sineGain (900)[0], at = r.sineGain (1000)[0], stop = r.sineGain (1120)[0];
        check ("Brickwall (lineaire) : intact a 900 Hz, -3 dB a 1 kHz, >= 60 dB d'attenuation 1/6 d'octave plus haut",
               std::abs (pass) < 0.3 && std::abs (at + 3.0) < 0.6 && stop < -60.0, db (pass) + " / " + db (at) + " / " + db (stop));
        setPhaseMode (r, 0);
        const double zl = r.sineGain (2000)[0];
        check ("Brickwall en zero latence : 96 dB/oct (une octave plus haut ~ -96 dB)", std::abs (zl + 96.0) < 3.0, db (zl));
    }
}

String typeLabel (int t)
{
    static const char* n[] = { "Cloche", "Shelf grave", "Coupe-bas", "Shelf aigu", "Coupe-haut", "Notch", "Passe-bande", "Tilt", "Passe-tout", "Tilt plat" };
    return n[t];
}

// --- Continuous slopes: filter design ---
void testSlopeDesign()
{
    section ("Pentes continues (calcul des filtres) : coupure, pente, continuite, stabilite");
    using eq::Slope;
    const double sr = 48000;
    {
        double w3 = 0, bump = -100, ideal = 0; String where;
        for (int type : { eq::LowCut, eq::HighCut })
            for (double s = 6.5; s < 96.0; s += 0.7)
            {
                const eq::AnalogCurve c (type, 1000, 0, 0.7071067811865476, Slope (s));
                w3 = jmax (w3, std::abs (c.db (1000) + 3.0103));
                for (double o = -5; o <= 5; o += 0.05)     // o > 0 = towards the pass band
                {
                    const double d = c.db (1000.0 * std::pow (2.0, type == eq::LowCut ? o : -o));
                    if (o >= 0) bump = jmax (bump, d);
                    const double perfect = -10.0 * std::log10 (1.0 + std::pow (2.0, -2.0 * s / 6.0 * o));
                    if (perfect > -100.0 && std::abs (d - perfect) > ideal) { ideal = std::abs (d - perfect); where = String (s, 1) + " dB/oct, " + String (o, 1) + " oct"; }
                }
            }
        check ("Coupe-bas / coupe-haut, 128 pentes de 6,5 a 95,8 dB/oct chacun : -3 dB a la coupure", w3 < 0.01, "ecart " + db (w3));
        check ("... aucune bosse audible dans la bande passante (< 0.2 dB)", bump < 0.2, db (bump));
        check ("... courbe ideale suivie jusqu'a -100 dB (< 2.5 dB)", ideal < 2.5, db (ideal) + " a " + where);
    }
    {
        double ends = 0, mid = 0, rise = 0;
        for (int type : { eq::LowShelf, eq::HighShelf, eq::TiltShelf })
            for (double g : { -18.0, 6.0, 24.0 })
                for (double s = 6.0; s <= 96.0; s += 1.9)
                {
                    const eq::AnalogCurve c (type, 1000, g, 0.7071067811865476, Slope (s));
                    const double off = type == eq::TiltShelf ? -g * 0.5 : 0.0, lo = c.db (1e-3), hi = c.db (1e9);
                    ends = jmax (ends, std::abs (lo - ((type == eq::LowShelf ? g : 0.0) + off)), std::abs (hi - ((type == eq::LowShelf ? 0.0 : g) + off)));
                    mid  = jmax (mid, std::abs (c.db (1000) - (g * 0.5 + off)));
                    double prev = lo;
                    const double dir = (type == eq::LowShelf ? -1.0 : 1.0) * (g > 0 ? 1.0 : -1.0);
                    for (double o = -8; o <= 8; o += 0.1) { const double d = c.db (1000.0 * std::pow (2.0, o)); rise = jmax (rise, dir * (prev - d)); prev = d; }
                }
        check ("Shelves et Tilt, 6 a 96 dB/oct : gain exact aux extremites, moitie du gain a la frequence", ends < 0.05 && mid < 0.01, db (ends) + " / " + db (mid));
        check ("... sans oscillation (courbe monotone a 0.1 dB pres)", rise < 0.1, db (rise));
        const double soft = eq::analogMagnitudeDb (eq::HighShelf, 1000, 12, 0.7071, Slope (12), 700), steep = eq::analogMagnitudeDb (eq::HighShelf, 1000, 12, 0.7071, Slope (48), 700);
        check ("Shelf aigu +12 dB a 1 kHz : 48 dB/oct touche moins 700 Hz que 12 dB/oct", steep < soft - 1.5, db (steep) + " contre " + db (soft));
    }
    {
        double peak = 0, edge = 0, far = 0;
        for (double g : { -18.0, 6.0, 24.0 })
            for (double q : { 0.5, 1.0, 6.0 })
                for (double s = 12.0; s <= 96.0; s += 1.9)
                {
                    const eq::AnalogCurve c (eq::Bell, 1000, g, q, Slope (s));
                    const double half = std::asinh (1.0 / (2.0 * q));
                    peak = jmax (peak, std::abs (c.db (1000) - g));
                    edge = jmax (edge, std::abs (c.db (1000.0 * std::exp (half)) - g * 0.5), std::abs (c.db (1000.0 * std::exp (-half)) - g * 0.5));
                    far  = jmax (far, std::abs (c.db (1e-2)), std::abs (c.db (1e8)));
                }
        check ("Cloche, 12 a 96 dB/oct : gain exact au centre, largeur conservee (moitie du gain aux bords)", peak < 0.01 && edge < 0.01 && far < 0.05,
               db (peak) + " / " + db (edge) + " / " + db (far));
        const double soft = eq::analogMagnitudeDb (eq::Bell, 1000, 12, 1, eq::kSlope12, 3000), steep = eq::analogMagnitudeDb (eq::Bell, 1000, 12, 1, Slope (72), 3000);
        check ("Cloche raide : ne deborde plus a 3 kHz", soft > 1.0 && steep < 0.05, db (steep) + " contre " + db (soft));
        const eq::AnalogCurve notch (eq::Notch, 1000, 0, 2, Slope (45)), pass (eq::BandPass, 1000, 0, 2, Slope (45));
        const double e = 1000.0 * std::exp (std::asinh (0.25));
        check ("Notch / Passe-bande a 45 dB/oct : -3 dB aux bords, centre a -80 dB ou moins / 0 dB",
               std::abs (notch.db (e) + 3.01) < 0.05 && std::abs (pass.db (e) + 3.01) < 0.05 && notch.db (1000.001) < -80 && std::abs (pass.db (1000)) < 0.05,
               db (notch.db (e)) + " / " + db (pass.db (e)) + " / " + db (notch.db (1000.001)) + " / " + db (pass.db (1000)));
    }
    {
        // turning the knob by 0.1 dB/oct must never make the curve jump, whole orders included
        double worst = 0; String where;
        for (int type : { eq::Bell, eq::LowShelf, eq::LowCut, eq::HighShelf, eq::HighCut, eq::Notch, eq::BandPass, eq::TiltShelf })
            for (double q : { 0.4, 0.7071, 3.0 })
                for (int i = eq::isBandShaped (type) ? 120 : 60; i < 960; ++i)
                {
                    const eq::AnalogCurve a (type, 1000, 12, q, Slope (i * 0.1)), b (type, 1000, 12, q, Slope ((i + 1) * 0.1));
                    for (double o = -3; o <= 3; o += 0.23)
                    {
                        const double f = 1000.0 * std::pow (2.0, o), da = a.db (f), dbb = b.db (f);
                        if (da > -40 && std::abs (da - dbb) > worst) { worst = std::abs (da - dbb); where = typeLabel (type) + " Q " + String (q, 1) + " a " + String (i * 0.1, 1) + " dB/oct, " + String (o, 1) + " oct"; }
                    }
                }
        check ("Continuite : 0,1 dB/oct de plus ne deplace jamais la courbe de plus de 0.6 dB", worst < 0.6, db (worst) + " (" + where + ")");
    }
    {
        int unstable = 0, total = 0; double worst = 0; String where;
        for (int type : { eq::Bell, eq::LowShelf, eq::LowCut, eq::HighShelf, eq::HighCut, eq::Notch, eq::BandPass, eq::TiltShelf })
            for (double f : { 10.0, 100.0, 3000.0, 23900.0 })
                for (double q : { 0.025, 0.7071, 40.0 })
                    for (double g : { -60.0, 3.0, 60.0 })
                        for (double s = 6.0; s <= 96.0; s += 2.3)
                        {
                            const auto c = eq::design (type, f, g, q, Slope (s), sr);
                            ++total;
                            for (int i = 0; i < c.n; ++i)
                            {
                                const auto& x = c.s[(size_t) i];
                                if (! (std::abs (x.a2) < 1.0 && std::abs (x.a1) < 1.0 + x.a2)) { ++unstable; where = typeLabel (type) + " " + String (f) + " Q " + String (q, 3) + " g " + String (g) + " s " + String (s, 1); break; }
                            }
                            if (f < 200 && std::abs (g) < 10 && q > 0.1)      // far below Nyquist: digital = analog
                                worst = jmax (worst, std::abs (eq::magnitudeDb (c, f * 1.1, sr) - eq::analogMagnitudeDb (type, f, g, q, Slope (s), f * 1.1)));
                        }
        check ("Stabilite : poles dans le cercle unite pour " + String (total) + " reglages, extremes compris", unstable == 0, String (unstable) + " instables " + where);
        check ("Filtre numerique = prototype analogique loin de Nyquist (< 0.1 dB)", worst < 0.1, db (worst));
    }
    {
        double worst = 0;
        for (int i = 0; i < eq::numSlopes; ++i) worst = jmax (worst, std::abs (eq::slopeFromNorm (i / 8.0) - eq::slopeDb[i]), std::abs (eq::slopeToNorm (eq::slopeDb[i]) - i / 8.0));
        for (double s = 6; s < 96; s += 0.3) worst = jmax (worst, std::abs (eq::slopeFromNorm (eq::slopeToNorm (s)) - s));
        check ("Automation : les 9 anciens crans gardent leur position", worst < 1e-9, String (worst));
    }
}

// --- Continuous slopes on the hosted VST3 ---
void testSlopeHosted()
{
    section ("Pentes continues sur le VST3 (mesures, modes de phase, clics, anciens projets)");
    const double sr = 48000;
    auto setSlope = [] (Rig& r, int b, double s) { r.param ("Bande " + String (b + 1) + " Pente")->setValueNotifyingHost ((float) eq::slopeToNorm (s)); };
    struct Case { const char* name; int type; float f, g, q; double s; };
    const Case cases[] = { { "Coupe-bas 31 dB/oct", eq::LowCut, 200, 0, 0.7071f, 31 }, { "Coupe-haut 9 dB/oct", eq::HighCut, 2000, 0, 0.7071f, 9 },
                           { "Cloche 40 dB/oct", eq::Bell, 1000, 9, 1, 40 }, { "Shelf aigu 48 dB/oct", eq::HighShelf, 3000, -8, 0.7071f, 48 },
                           { "Shelf grave 7 dB/oct", eq::LowShelf, 300, 8, 0.7071f, 7 }, { "Notch 24 dB/oct", eq::Notch, 1000, 0, 2, 24 },
                           { "Passe-bande 65 dB/oct", eq::BandPass, 1000, 0, 1, 65 } };
    for (auto& c : cases)
    {
        Rig r (sr, 512);
        r.band (0, c.type, c.f, c.g, c.q); setSlope (r, 0, c.s);
        r.settle (0.3);
        const auto cas = eq::design (c.type, c.f, c.g, c.q, eq::Slope (c.s), sr);
        double worst = 0, worstLin = 0;
        const double fs[] = { 80.0, 150.0, 400.0, 700.0, 1500.0, 2500.0, 5000.0 };
        for (double f : fs) { const double e = eq::magnitudeDb (cas, f, sr); if (e > -60) worst = jmax (worst, std::abs (r.sineGain (f)[0] - e)); }
        setPhaseMode (r, 2);
        for (double f : fs) { const double e = eq::analogMagnitudeDb (c.type, c.f, c.g, c.q, eq::Slope (c.s), f); if (e > -50) worstLin = jmax (worstLin, std::abs (r.sineGain (f)[0] - e)); }
        check (String (c.name) + " : son = courbe affichee (zero latence < 0.1 dB, lineaire < 0.3 dB)", worst < 0.1 && worstLin < 0.3, db (worst) + " / " + db (worstLin));
    }
    {
        Rig r (48000, 256);
        r.band (0, eq::LowCut, 300, 0, 0.7071f); setSlope (r, 0, 25); r.settle (0.3);
        const double k = clickTest (r, [&] { setSlope (r, 0, 29); });
        check ("Pente 25 -> 29 dB/oct pendant la lecture : pas de clic", k < 1.5, String (k, 2));
    }
    for (int type : { (int) eq::LowCut, (int) eq::Bell, (int) eq::HighShelf })
    {
        // the knob turned from one end to the other within a second, while a 1 kHz tone plays
        Rig r (48000, 128);
        r.band (0, type, type == eq::LowCut ? 700.0f : 800.0f, 9, 0.7071f); setSlope (r, 0, 12); r.settle (0.3);
        const int n = 72000;
        AudioBuffer<float> io (2, n);
        for (int i = 0; i < n; ++i) for (int c = 0; c < 2; ++c) io.setSample (c, i, 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / sr));
        MidiBuffer midi;
        for (int s = 0; s < n; s += 128)
        {
            if (s >= 12000 && s < 60000) setSlope (r, 0, 12.0 + 84.0 * (s - 12000) / 48000.0);
            AudioBuffer<float> view (io.getArrayOfWritePointers(), 2, s, jmin (128, n - s));
            r.p->processBlock (view, midi);
        }
        const double k = clickRatio (io, 0, 11000, n - 1, 2.0 * MathConstants<double>::pi * 1000.0 / sr);
        check (typeLabel (type) + " : balayage 12 -> 96 dB/oct en 1 s sans clic", k < 1.5, String (k, 2));
    }
    {
        // wide steep bell moved by its dynamics: the sections must stay consistent while the gain moves
        Rig r (48000, 128);
        r.band (0, eq::Bell, 1000, 12, 0.3f); setSlope (r, 0, 40);
        r.set (0, "Dynamique", 1.0f); r.set (0, "Plage dynamique", -24.0f); r.set (0, "Seuil", -40.0f);
        r.settle (0.3);
        const int n = 96000;
        AudioBuffer<float> io (2, n);
        for (int i = 0; i < n; ++i)
        {
            const double env = 0.02 + 0.2 * (0.5 - 0.5 * std::cos (2.0 * MathConstants<double>::pi * 2.0 * i / sr));
            for (int c = 0; c < 2; ++c) io.setSample (c, i, (float) (env * std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / sr)));
        }
        r.run (io);
        double worst = 0;
        for (int s = 24000; s + 480 < n; s += 240) worst = jmax (worst, clickRatio (io, 0, s, s + 480, 2.0 * MathConstants<double>::pi * 1000.0 / sr));
        check ("Cloche large et raide en dynamique (+12 -> -12 dB) : pas de clic", worst < 1.5, String (worst, 2));
    }
    {
        // a project saved by version 8: step indices, and a bell that remembered an unused slope
        MemoryBlock state;
        {
            Rig r (48000, 512);
            r.band (0, eq::LowCut, 100, 0, 0.7071f); r.band (1, eq::Bell, 1000, 6, 1); r.band (2, eq::HighCut, 9000, 0, 0.7071f);
            r.settle();
            r.p->getStateInformation (state);
        }
        auto outer = AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
        auto* comp = outer->getChildByName ("IComponent");
        MemoryBlock inner; inner.fromBase64Encoding (comp->getAllSubText());
        auto xml = AudioProcessor::getXmlFromBinary (inner.getData(), (int) inner.getSize());
        xml->setAttribute ("stateVersion", 8);
        for (int b = 0; b < kNumBands; ++b)
            xml->getChildByAttribute ("id", params::bandId (b, "slope"))->setAttribute ("value", b == 0 ? 3.0 : b == 1 ? 5.0 : b == 2 ? 8.0 : 1.0);
        MemoryBlock oldInner; AudioProcessor::copyXmlToBinary (*xml, oldInner);
        comp->deleteAllTextElements(); comp->addTextElement (oldInner.toBase64Encoding());
        MemoryBlock old; AudioProcessor::copyXmlToBinary (*outer, old);
        Rig r (48000, 512);
        r.p->setStateInformation (old.getData(), (int) old.getSize());
        r.settle();
        const double s0 = stateValue (*r.p, "b0_slope"), s1 = stateValue (*r.p, "b1_slope"), s2 = stateValue (*r.p, "b2_slope"), s3 = stateValue (*r.p, "b3_slope");
        check ("Projet v8 : cran 3 -> 24 dB/oct, Brickwall conserve, bandes inutilisees a 12", s0 == 24.0 && s2 == 120.0 && s3 == 12.0, String (s0) + " / " + String (s2) + " / " + String (s3));
        check ("Projet v8 : une Cloche garde son ancien son (12 dB/oct, meme si un cran etait memorise)", s1 == 12.0, String (s1));
        const double g = r.sineGain (50)[0], e = eq::magnitudeDb (eq::design (eq::LowCut, 100, 0, 0.7071, eq::slopeFromIndex (3), sr), 50, sr);
        check ("Projet v8 : son identique a 50 Hz", std::abs (g - e) < 0.1, db (g));
    }
    {
        const auto v1 = bandclip::fromText ("<PrismEQBands version=\"1\"><BAND type=\"2\" freq=\"100\" slope=\"5\"/><BAND type=\"0\" freq=\"900\" slope=\"5\"/></PrismEQBands>");
        check ("Bandes copiees avec une ancienne version : pentes converties", v1.size() == 2 && v1[0].at ("slope") == 48.0f && v1[1].at ("slope") == 12.0f);
    }
}

// --- Collisions between two tracks: the meter alone ---
void testCollisionMeter()
{
    section ("Collisions entre pistes (calcul)");
    using CM = eq::CollisionMeter;
    auto hump = [] (double f, float top, double octaves = 0.5)
    {
        CM::Levels l;
        for (int i = 0; i < CM::size; ++i) { const double o = std::log2 (CM::freqAt (i) / f) / octaves; l[(size_t) i] = (float) jmax (-120.0, top - 12.0 * o * o); }
        return l;
    };
    auto settle = [] (CM& m, const CM::Levels& a, const CM::Levels& b, double s) { for (double t = 0; t < s; t += 0.1) m.update (a, b, 0.1); };
    {
        CM m; settle (m, hump (100, -10), hump (110, -14), 2);
        const auto sp = CM::spots (m.scores());
        check ("Deux sons forts au meme endroit : collision franche, un seul marqueur", m.worst() > 0.9f && sp.size() == 1 && std::abs (std::log2 (sp[0].freq / 105.0)) < 0.2,
               String (m.worst(), 2) + " a " + String (sp.empty() ? 0.0 : sp[0].freq, 0) + " Hz");
    }
    { CM m; settle (m, hump (100, -10), hump (3000, -10), 2); check ("Frequences differentes : aucune collision", m.worst() < 0.02f, String (m.worst(), 2)); }
    { CM m; settle (m, hump (100, -10), hump (100, -45), 2); check ("Une piste 35 dB plus faible : aucune collision (deja couverte)", m.worst() < 0.02f, String (m.worst(), 2)); }
    { CM m; settle (m, hump (100, -80), hump (100, -80), 2); check ("Silence (-80 dB) : aucune collision", m.worst() == 0.0f, String (m.worst(), 2)); }
    {
        CM m; const auto on = hump (100, -10), off = hump (100, -120);
        for (int i = 0; i < 100; ++i) m.update (i % 10 < 5 ? on : off, i % 10 < 5 ? off : on, 0.1);
        check ("Sons qui alternent sans jamais se superposer : aucune collision", m.worst() < 0.02f, String (m.worst(), 2));
    }
    {
        CM m; settle (m, hump (100, -10), hump (100, -10), 2); settle (m, hump (100, -10), hump (100, -120), 4);
        check ("Apres la fin de la collision : le marqueur s'efface en 4 s", m.worst() < 0.05f, String (m.worst(), 2));
    }
    {
        CM m; CM::Levels flat; flat.fill (-20.0f);
        settle (m, flat, flat, 2);
        check ("Deux mix complets superposes : 4 marqueurs au plus", CM::spots (m.scores()).size() == 4, String ((int) CM::spots (m.scores()).size()));
    }
}

// --- Copy / paste of bands (text format exchanged through the system clipboard) ---
void testClipboard()
{
    section ("Copier / coller de bandes entre instances");
    bandclip::Band a { { "type", (float) eq::Bell }, { "freq", 1234.5f }, { "gain", -3.25f }, { "q", 2.5f }, { "stereo", 3.0f },
                       { "dynon", 1.0f }, { "dyn", -6.0f }, { "thr", -24.0f }, { "atk", 3.5f }, { "rel", 150.0f } };
    bandclip::Band b { { "type", (float) eq::LowCut }, { "freq", 45.0f }, { "slope", 5.0f } };
    const auto text = bandclip::toText ({ a, b });
    const auto back = bandclip::fromText (text);
    check ("2 bandes -> texte -> 2 bandes identiques", back.size() == 2 && back[0] == a && back[1] == b, text.substring (0, 80) + "...");
    check ("Texte etranger dans le presse-papiers : ignore", bandclip::fromText ("Bonjour").empty() && bandclip::fromText ("<other/>").empty());
    check ("Bande incomplete (sans type) : ignoree",
           bandclip::fromText ("<PrismEQBands version=\"1\"><BAND freq=\"100\"/><BAND type=\"0\" freq=\"200\"/></PrismEQBands>").size() == 1);
}

// --- Auto gain (pink noise loudness kept constant) and phase invert ---
void testAutoGainInvert()
{
    section ("Gain automatique et inversion de phase");
    // Broadband level change (dB) of pink noise through the plugin
    auto pinkChange = [] (int type, float freq, float gain, bool autoGain)
    {
        Rig r (48000, 512);
        r.band (0, type, freq, gain, 1.0f);
        r.param ("Gain auto")->setValueNotifyingHost (autoGain ? 1.0f : 0.0f);
        r.settle (0.1);
        MessageManager::getInstance()->runDispatchLoopUntil (200);   // lets the plugin update its auto gain
        r.settle (0.2);
        const int n = 48000 * 3;
        AudioBuffer<float> io (2, n), ref (2, n);
        Random rnd (11);
        double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
        // audible band only: the generator also has energy below 20 Hz, which auto gain
        // deliberately ignores (it is computed over 20 Hz - 20 kHz)
        const auto hp = eq::design (eq::LowCut, 20.0, 0.0, 0.7071, eq::slopeFromIndex (3), 48000.0);
        double hz[eq::maxSections][2] {};
        for (int i = 0; i < n; ++i)
        {
            const double w = rnd.nextDouble() * 2.0 - 1.0;   // Paul Kellet's pink filter
            b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
            b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
            const float pink = (float) eq::run (hp, hz, (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362) * 0.05);
            b6 = w * 0.115926;
            for (int c = 0; c < 2; ++c) { io.setSample (c, i, pink); ref.setSample (c, i, pink); }
        }
        r.run (io);
        return 20.0 * std::log10 (io.getRMSLevel (0, n / 3, 2 * n / 3) / ref.getRMSLevel (0, n / 3, 2 * n / 3));
    };
    const double boostOff = pinkChange (eq::Bell, 1000, 6, false), boostOn = pinkChange (eq::Bell, 1000, 6, true);
    check ("Cloche +6 dB sans gain auto : le bruit rose monte", boostOff > 0.8, db (boostOff));
    check ("Cloche +6 dB avec gain auto : volume global inchange (< 0.3 dB)", std::abs (boostOn) < 0.3, db (boostOn));
    const double shelfOn = pinkChange (eq::HighShelf, 3000, -6, true), cutOn = pinkChange (eq::LowCut, 200, 0, true);
    check ("Shelf aigu -6 dB avec gain auto : volume global inchange (< 0.5 dB)", std::abs (shelfOn) < 0.5, db (shelfOn));
    check ("Coupe-bas 200 Hz avec gain auto : volume global inchange (< 0.5 dB)", std::abs (cutOn) < 0.5, db (cutOn));

    {
        Rig r (48000, 512);
        r.param ("Phase inversee")->setValueNotifyingHost (1.0f);
        r.settle (0.2);
        const int n = 24000;
        AudioBuffer<float> io (2, n), ref (2, n);
        Random rnd (5);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) { const float v = rnd.nextFloat() - 0.5f; io.setSample (c, i, v); ref.setSample (c, i, v); }
        r.run (io);
        float maxSum = 0;
        for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) maxSum = jmax (maxSum, std::abs (io.getSample (c, i) + ref.getSample (c, i)));
        check ("Phase inversee : sortie = -entree, exactement", maxSum == 0.0f, "ecart " + String (maxSum));
    }
    {
        Rig r (48000, 256);
        r.settle();
        const double k = clickTest (r, [&] { r.param ("Phase inversee")->setValueNotifyingHost (1.0f); });
        check ("Inversion de phase pendant la lecture : pas de clic", k < 1.5, String (k, 2));
    }
}

// --- Undo / redo history (logic; the plugin feeds it from edit gestures in its window) ---
void testUndo()
{
    section ("Historique Annuler / Retablir");
    UndoHistory h (3, 400.0);
    h.push ({ 0.0f }, 0);        // before edit 1 (value 0 -> 1)
    h.push ({ 1.0f }, 1000);     // before edit 2 (1 -> 2)
    auto s = h.undo ({ 2.0f });
    check ("Annuler revient a l'etat precedent", s == UndoHistory::Snapshot { 1.0f });
    s = h.undo (s);
    check ("Annuler deux fois", s == UndoHistory::Snapshot { 0.0f } && ! h.canUndo());
    s = h.redo (s);
    check ("Retablir", s == UndoHistory::Snapshot { 1.0f } && h.canRedo());
    h.push (s, 5000);
    check ("Une nouvelle modification efface les Retablir", ! h.canRedo());

    UndoHistory m (100, 400.0);
    m.push ({ 0.0f }, 0); m.push ({ 0.1f }, 100); m.push ({ 0.2f }, 300);   // one gesture touching several parameters
    auto u = m.undo ({ 0.3f });
    check ("Modifications rapprochees (< 400 ms) = une seule etape", u == UndoHistory::Snapshot { 0.0f } && ! m.canUndo());

    UndoHistory d (3, 0.0);
    for (int i = 0; i < 10; ++i) d.push ({ (float) i }, i * 1000.0);
    int steps = 0;
    UndoHistory::Snapshot cur { 10.0f };
    while (d.canUndo()) { cur = d.undo (cur); ++steps; }
    check ("Profondeur limitee (garde les plus recentes)", steps == 3 && cur == UndoHistory::Snapshot { 7.0f }, String (steps) + " etapes, retour a " + String (cur[0]));
}

// --- Solo: tested directly on the DSP module (solo is GUI state, not a host parameter) ---
struct SoloRig
{
    eq::BandSolo solo;
    double sr = 48000;
    SoloRig() { solo.prepare (sr); }

    // runs a sine through the solo for `seconds`, calling change(sampleIndex) before each 256-sample block
    template <typename Fn>
    AudioBuffer<float> run (double freq, double seconds, Fn&& targetAt)
    {
        const int n = (int) (sr * seconds);
        AudioBuffer<float> io (2, n);
        for (int i = 0; i < n; ++i)
            for (int c = 0; c < 2; ++c) io.setSample (c, i, 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * freq * i / sr));
        for (int s = 0; s < n; s += 256)
            solo.process (targetAt (s), io.getWritePointer (0, s), io.getWritePointer (1, s), jmin (256, n - s));
        return io;
    }

    double gain (int type, double bandF, double testF)
    {
        eq::SoloTarget t; t.band = 0; t.type = type; t.freq = bandF; t.q = 2.0;
        auto io = run (testF, 0.6, [&] (int) { return t; });
        const int n = io.getNumSamples();
        return 20.0 * std::log10 (io.getRMSLevel (0, n / 2, n / 2) / (0.25 / std::sqrt (2.0)));
    }
};

void testSolo()
{
    section ("Solo de bande (ecoute isolee)");
    {
        SoloRig r;
        auto io = r.run (1000, 0.2, [] (int) { return eq::SoloTarget(); });
        float maxDiff = 0;
        for (int i = 0; i < io.getNumSamples(); ++i)
            maxDiff = jmax (maxDiff, std::abs (io.getSample (0, i) - 0.25f * (float) std::sin (2.0 * MathConstants<double>::pi * 1000.0 * i / 48000.0)));
        check ("Sans solo : signal intact (bit a bit)", maxDiff == 0.0f, "ecart " + String (maxDiff));
    }
    {
        SoloRig a, b;
        const double at = a.gain (eq::Bell, 1000, 1000), away = b.gain (eq::Bell, 1000, 100);
        check ("Solo Cloche 1 kHz : on entend 1 kHz (~0 dB)", std::abs (at) < 0.5, db (at));
        check ("Solo Cloche 1 kHz : 100 Hz fortement attenue", away < -20.0, db (away));
    }
    {
        SoloRig a, b;
        const double below = a.gain (eq::LowCut, 200, 50), above = b.gain (eq::LowCut, 200, 2000);
        check ("Solo Coupe-bas 200 Hz : on entend ce qui est coupe (50 Hz ~0 dB)", std::abs (below) < 0.5, db (below));
        check ("Solo Coupe-bas 200 Hz : 2 kHz fortement attenue", above < -30.0, db (above));
    }
    {
        SoloRig a;
        const double g = a.gain (eq::HighShelf, 5000, 12000);
        check ("Solo Shelf aigu 5 kHz : 12 kHz audible (~0 dB)", std::abs (g) < 1.0, db (g));
    }
    {
        SoloRig r;
        eq::SoloTarget on; on.band = 0; on.type = eq::Bell; on.freq = 1000; on.q = 2.0;
        eq::SoloTarget other = on; other.band = 1; other.freq = 1500;
        const int t1 = 12032, t2 = 24064, t3 = 36096;
        auto io = r.run (1000, 1.0, [&] (int s) { return s < t1 ? eq::SoloTarget() : s < t2 ? on : s < t3 ? other : eq::SoloTarget(); });
        const double w = 2.0 * MathConstants<double>::pi * 1000.0 / 48000.0;
        const double k1 = clickRatio (io, 0, t1 - 480, t1 + 2400, w);
        const double k2 = clickRatio (io, 0, t2 - 480, t2 + 4800, w);
        const double k3 = clickRatio (io, 0, t3 - 480, t3 + 2400, w);
        check ("Solo active / change de bande / arrete : pas de clic", k1 < 1.5 && k2 < 1.5 && k3 < 1.5,
               String (k1, 2) + " / " + String (k2, 2) + " / " + String (k3, 2));
    }
}

// --- Spectrum analyzer: measured on the analysis module the GUI uses ---
struct AnaRig
{
    eq::SpectrumAnalyzer an;
    eq::AnalyzerSettings s;
    double sr = 48000, t = 0;
    Random rnd { 3 };

    // feed `frames` GUI frames of 1600 samples (30 fps at 48 kHz) of a signal, computing after each
    template <typename Fn>
    void feed (int frames, Fn&& sample)
    {
        float buf[1600];
        for (int f = 0; f < frames; ++f)
        {
            for (int i = 0; i < 1600; ++i) { buf[i] = (float) sample (t); t += 1.0 / sr; }
            an.push (buf, 1600);
            an.compute (sr, s);
        }
    }
    static double sine (double tt, double f, double a) { return a * std::sin (2.0 * MathConstants<double>::pi * f * tt); }
};

void testAnalyzer()
{
    section ("Analyseur de spectre (niveau, inclinaison, pics, gel, vitesse, lissage)");
    const double ampDb = 20.0 * std::log10 (0.5);   // -6.02 dBFS
    for (int order = 11; order <= 14; ++order)
    {
        AnaRig r; r.s.order = order; r.s.tiltDb = 0;
        const int n = 1 << order;
        const double f = 100.0 * r.sr / n * (n / 4096.0);   // exactly on a bin, ~1.2 kHz
        const int bin = (int) std::lround (f * n / r.sr);
        r.feed (40, [&] (double tt) { return AnaRig::sine (tt, f, 0.5); });
        const double lv = r.an.dbAt (bin);
        check ("FFT " + String (n) + " : sinus -6.02 dBFS lu a " + String (f, 0) + " Hz", std::abs (lv - ampDb) < 0.1, db (lv));
    }
    {
        AnaRig r; r.s.tiltDb = 0;
        r.feed (40, [&] (double tt) { return AnaRig::sine (tt, 1000.0, 0.5); });
        const double lv = r.an.levelAt (1000.0, r.sr);
        check ("Sinus 1 kHz entre deux points FFT : erreur < 1.5 dB (fenetre de Hann)", lv < ampDb + 0.1 && lv > ampDb - 1.5, db (lv));
    }
    {
        AnaRig r; r.s.tiltDb = 4.5;
        const int n = r.an.fftSize();
        const double f = std::round (4000.0 * n / r.sr) * r.sr / n;
        r.feed (40, [&] (double tt) { return AnaRig::sine (tt, f, 0.5); });
        const double expect = ampDb + 4.5 * std::log2 (f / 1000.0);
        const double lv = r.an.levelAt (f, r.sr);
        check ("Inclinaison 4.5 dB/oct : sinus a ~4 kHz affiche +9 dB", std::abs (lv - expect) < 0.1, db (lv) + " / attendu " + db (expect));
    }
    {
        AnaRig r; r.s.order = 13;
        r.feed (40, [&] (double tt) { return AnaRig::sine (tt, 100.0, 0.3) + AnaRig::sine (tt, 3000.0, 0.2) + (r.rnd.nextDouble() - 0.5) * 6e-4; });
        const auto& pk = r.an.peaks();
        bool has100 = false, has3k = false;
        String list;
        for (auto& p : pk) { list << String (p.freq, 1) << " Hz  "; has100 = has100 || std::abs (p.freq - 100.0) < 1.0; has3k = has3k || std::abs (p.freq - 3000.0) < 6.0; }
        check ("Pics detectes : 100 Hz et 3 kHz (precision < 1 %), rien d'autre", has100 && has3k && pk.size() == 2, list);
    }
    {
        int falsePeaks = 0; String where;
        for (int order = 11; order <= 14; ++order)
        {
            AnaRig r; r.s.order = order;
            r.feed (40, [&] (double) { return (r.rnd.nextDouble() - 0.5) * 0.5; });
            falsePeaks += (int) r.an.peaks().size();
            for (auto& p : r.an.peaks()) where << String (p.freq, 0) << " Hz (FFT " << (1 << order) << ")  ";
        }
        check ("Bruit blanc seul : aucun faux pic (4 tailles de FFT)", falsePeaks == 0, falsePeaks == 0 ? String ("0") : where);
    }
    {
        AnaRig r;
        r.feed (40, [&] (double tt) { return AnaRig::sine (tt, 1000.0, 0.5); });
        const float before = r.an.levelAt (1000.0, r.sr);
        r.an.setFrozen (true);
        r.feed (30, [] (double) { return 0.0; });
        const float frozen = r.an.levelAt (1000.0, r.sr);
        r.an.setFrozen (false);
        r.feed (30, [] (double) { return 0.0; });
        const float after = r.an.levelAt (1000.0, r.sr);
        check ("Gel : le spectre ne bouge plus (1 s de silence)", frozen == before, db (before) + " -> " + db (frozen));
        check ("Degel : le spectre reprend (silence -> niveau qui chute)", after < before - 40.0f, db (after));
    }
    {
        AnaRig fast, slow; fast.s.speed = 0; slow.s.speed = 2;
        for (auto* r : { &fast, &slow })
        {
            r->feed (40, [&] (double tt) { return AnaRig::sine (tt, 1000.0, 0.5); });
            r->feed (6, [] (double) { return 0.0; });
        }
        const float lf = fast.an.levelAt (1000.0, fast.sr), ls = slow.an.levelAt (1000.0, slow.sr);
        check ("Vitesse : apres 0.2 s de silence, le mode lent retombe moins vite que le rapide", ls > lf + 20.0f, "lent " + db (ls) + " / rapide " + db (lf));
    }
    {
        auto spread = [] (double smoothOct)
        {
            AnaRig r; r.s.smoothOct = smoothOct; r.s.speed = 0;
            r.feed (20, [&] (double) { return (r.rnd.nextDouble() - 0.5) * 0.5; });
            const int n = r.an.fftSize();
            double sum = 0, sum2 = 0; int cnt = 0;
            for (int k = (int) (1000.0 * n / r.sr); k <= (int) (10000.0 * n / r.sr); ++k)
            {
                const double v = r.an.dbAt (k) - 4.5 * std::log2 ((k * r.sr / n) / 1000.0);
                sum += v; sum2 += v * v; ++cnt;
            }
            return std::sqrt (sum2 / cnt - (sum / cnt) * (sum / cnt));
        };
        const double raw = spread (0.0), smooth = spread (1.0 / 3.0);
        check ("Lissage 1/3 octave : spectre de bruit nettement plus lisse", smooth < raw * 0.5, "ecart-type " + String (raw, 2) + " -> " + String (smooth, 2) + " dB");
    }
    {
        eq::AnalyzerFifo fifo;
        std::vector<float> big (100000, 0.1f);
        fifo.push (big.data(), (int) big.size());
        std::vector<float> out (200000);
        const int got = fifo.pull (out.data(), (int) out.size());
        check ("File audio -> interface pleine : pas de blocage ni debordement", got <= eq::AnalyzerFifo::capacity && got > 0, String (got) + " echantillons recus");
    }
}

// --- Stability: open / close the real plugin window repeatedly while audio runs ---
void testEditor()
{
    section ("Interface : ouverture / fermeture repetee pendant le traitement audio");
    // This test opens real windows 20 times, which steals focus from whatever the user is
    // doing (games, DAW...). It runs on GitHub (CI=true) or when PRISMEQ_GUI_TESTS=1.
    if (SystemStats::getEnvironmentVariable ("CI", {}).isEmpty() && SystemStats::getEnvironmentVariable ("PRISMEQ_GUI_TESTS", {}) != "1")
    {
        std::cout << "  (saute sur ce PC : ouvre des fenetres. Lance sur GitHub, ou avec PRISMEQ_GUI_TESTS=1)" << std::endl;
        return;
    }
    Rig r (48000, 512);
    r.band (0, eq::Bell, 1000, 6, 1);
    r.band (1, eq::LowCut, 40, 0, 0.7071f, 3);
    r.settle (0.2);
    bool allOpened = true;
    double tCreate = 0, tShow = 0, tLoop = 0, tAudio = 0, tClose = 0;
    auto now = [] { return Time::getMillisecondCounterHiRes(); };
    for (int i = 0; i < 20; ++i)
    {
        double t = now();
        std::unique_ptr<AudioProcessorEditor> ed (r.p->createEditorIfNeeded());
        tCreate += now() - t; t = now();
        if (ed == nullptr) { allOpened = false; break; }
        ed->addToDesktop (ComponentPeer::windowIsTemporary);
        ed->setVisible (true);
        tShow += now() - t; t = now();
        MessageManager::getInstance()->runDispatchLoopUntil (40);   // lets timers / painting run
        tLoop += now() - t; t = now();
        r.sineGain (1000, 0.25f, 0.25f, 0.05);                       // audio while the window is open
        tAudio += now() - t; t = now();
        ed->setVisible (false);
        ed.reset();
        tClose += now() - t;
    }
    check ("20 ouvertures / fermetures de la fenetre sans crash", allOpened);
    const double perOpen = (tCreate + tShow) / 20.0;
    std::cout << "        (moyennes : creation " << String (tCreate / 20, 0) << " ms, affichage " << String (tShow / 20, 0)
              << " ms, boucle " << String (tLoop / 20, 0) << " ms, audio " << String (tAudio / 20, 0) << " ms, fermeture " << String (tClose / 20, 0) << " ms)" << std::endl;
    // Informational only: in this test host an EMPTY editor already takes ~0.9 s to open
    // (VST3 view + native window creation), so absolute timings say little about PrismEQ itself.
    std::cout << "        (info) ouverture moyenne " << String (perOpen, 0) << " ms dans ce banc ; une fenetre vide y prend ~930 ms" << std::endl;
    const double g = r.sineGain (1000)[0];
    check ("Audio intact apres fermeture (Bell +6 dB, pas de solo resident)", std::abs (g - 6.0) < 0.1, db (g));
}

// --- Display math used by the EQ graph (axis, zoom, notes) ---
void testDisplayMath()
{
    section ("Calculs d'affichage (axe, zoom, notes)");
    display::FreqAxis ax; ax.lo = 10; ax.hi = 30000; ax.x0 = 0; ax.width = 1000;
    double worst = 0;
    for (double f : { 20.0, 440.0, 1000.0, 19999.0 }) worst = jmax (worst, std::abs (ax.toFreq (ax.toX (f)) - f) / f);
    check ("Axe : frequence -> pixel -> frequence sans perte", worst < 1e-9, String (worst));

    const double x1k = ax.toX (1000.0);
    ax.zoomAround (x1k, 0.5, 10.0, 30000.0);
    check ("Zoom x2 autour de 1 kHz : 1 kHz reste sous la souris", std::abs (ax.toFreq (x1k) - 1000.0) < 1e-6, String (ax.toFreq (x1k), 3) + " Hz");
    for (int i = 0; i < 30; ++i) ax.zoomAround (x1k, 0.5, 10.0, 30000.0);
    check ("Zoom maximum : au moins une octave visible", ax.hi / ax.lo > 1.999, String (ax.hi / ax.lo, 3));
    for (int i = 0; i < 30; ++i) ax.zoomAround (500, 2.0, 10.0, 30000.0);
    check ("Dezoom maximum : revient a 10 Hz - 30 kHz", std::abs (ax.lo - 10.0) < 1e-6 && std::abs (ax.hi - 30000.0) < 1e-3, String (ax.lo, 2) + " - " + String (ax.hi, 0));

    check ("440 Hz = A4", display::noteName (440.0) == "A4", display::noteName (440.0));
    check ("261.63 Hz = C4 (do central)", display::noteName (261.63) == "C4", display::noteName (261.63));
    check ("30 Hz = B0 / A#0 voisin, ecart en cents coherent", display::noteName (30.0) == "B0" && std::abs (display::centsOff (30.0)) <= 50,
           String (display::noteName (30.0)) + " " + String (display::centsOff (30.0)) + " c");
    check ("Aimantation : 1000 Hz -> B5 (987.77 Hz)", std::abs (display::snapToNote (1000.0) - 987.767) < 0.01, String (display::snapToNote (1000.0), 3));
}
} // namespace

int main (int argc, char* argv[])
{
    ScopedJuceInitialiser_GUI juceInit;
    gPluginPath = argc > 1 ? String (argv[1])
                           : File::getCurrentWorkingDirectory().getChildFile ("build/PrismEQ_artefacts/Release/VST3/PrismEQ.vst3").getFullPathName();
    std::cout << "PrismEQ - banc de test\nPlugin : " << gPluginPath << std::endl;

    try
    {
        testLoad();
        testNeutral();
        testFrequencyAndGain();
        testCurveMatchesEngine();
        testCuts();
        testSampleRatesAndBlocks();
        testStereo();
        testState();
        testTextEntry();
        testNaN();
        testClicks();
        testGlobal();
        testSolo();
        testDisplayMath();
        testEditor();
        testAnalyzer();
        testDynamic();
        testSidechain();
        testDetectorFilter();
        testDynamicMigration();
        testPresets();
        testUndo();
        testAutoGainInvert();
        testClipboard();
        testFirDesign();
        testPhaseModes();
        testFlatTiltBrickwall();
        testSlopeDesign();
        testSlopeHosted();
        testCollisionMeter();
        testSketch();
        testMatch();
        testSpectralModule();
        testSpectralHosted();
        testCharacterModule();
        testCharacterHosted();
        testCpu();
    }
    catch (const std::exception& e)
    {
        std::cout << "\n[ERREUR FATALE] " << e.what() << std::endl;
        return 2;
    }

    std::cout << "\n==============================\n" << gPass << " reussis, " << gFail << " echoues\n";
    return gFail == 0 ? 0 : 1;
}
