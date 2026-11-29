#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

namespace
{
NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float s, float e, float n) { return s * std::pow (e / s, n); },
             [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
             [] (float s, float e, float v) { return jlimit (s, e, v); } };
}

String freqText (float v, int)
{
    return v < 1000.0f ? String (v, v < 100.0f ? 1 : 0) + " Hz" : String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz";
}
String dbText (float v, int)  { return (v > 0.0f ? "+" : "") + String (v, 1) + " dB"; }
String qText (float v, int)   { return String (v, v < 10.0f ? 2 : 1); }
String pctText (float v, int) { return String (roundToInt (v)) + " %"; }
} // namespace

const StringArray& PrismEQProcessor::typeNames()
{
    static const StringArray t { String::fromUTF8 ("Cloche"), String::fromUTF8 ("Shelf grave"), String::fromUTF8 ("Coupe-bas"),
                                 String::fromUTF8 ("Shelf aigu"), String::fromUTF8 ("Coupe-haut"), String::fromUTF8 ("Notch"),
                                 String::fromUTF8 ("Passe-bande"), String::fromUTF8 ("Tilt") };
    return t;
}
const StringArray& PrismEQProcessor::slopeNames()
{
    static const StringArray t { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct" };
    return t;
}
const StringArray& PrismEQProcessor::stereoNames()
{
    static const StringArray t { String::fromUTF8 ("Stéréo"), String::fromUTF8 ("Gauche"), String::fromUTF8 ("Droite"),
                                 String::fromUTF8 ("Mid"), String::fromUTF8 ("Side") };
    return t;
}

AudioProcessorValueTreeState::ParameterLayout PrismEQProcessor::createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Sortie", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (dbText)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "scale", 1 }, "Echelle de gain", NormalisableRange<float> (0.0f, 200.0f, 0.1f), 100.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pctText)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "analyzer", 1 }, "Analyseur", StringArray { "Off", "Pre", "Post", "Pre + Post" }, 3));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "range", 1 }, "Echelle affichage", StringArray { "3 dB", "6 dB", "12 dB", "30 dB" }, 2));

    for (int b = 0; b < kNumBands; ++b)
    {
        const String n = "Bande " + String (b + 1) + " ";
        auto g = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b), "Bande " + String (b + 1), "|");
        const float defFreq = 30.0f * std::pow (500.0f, (float) b / (float) (kNumBands - 1));

        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { pid (b, "used"), 1 }, n + "Existe", false));
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { pid (b, "on"), 1 }, n + "On", true));
        g->addChild (std::make_unique<AudioParameterChoice> (ParameterID { pid (b, "type"), 1 }, n + "Type", typeNames(), 0));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (b, "freq"), 1 }, n + "Frequence", logRange (10.0f, 30000.0f), defFreq,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (freqText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (b, "gain"), 1 }, n + "Gain", NormalisableRange<float> (-30.0f, 30.0f, 0.01f), 0.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (dbText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (b, "q"), 1 }, n + "Q", logRange (0.025f, 40.0f), 1.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (qText)));
        g->addChild (std::make_unique<AudioParameterChoice> (ParameterID { pid (b, "slope"), 1 }, n + "Pente", slopeNames(), 1));
        g->addChild (std::make_unique<AudioParameterChoice> (ParameterID { pid (b, "stereo"), 1 }, n + "Stereo", stereoNames(), 0));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (b, "dyn"), 1 }, n + "Plage dynamique", NormalisableRange<float> (-30.0f, 30.0f, 0.01f), 0.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (dbText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { pid (b, "thr"), 1 }, n + "Seuil", NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -30.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (dbText)));
        layout.add (std::move (g));
    }
    return layout;
}

PrismEQProcessor::PrismEQProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PARAMS", createLayout())
{
    for (int b = 0; b < kNumBands; ++b)
    {
        auto& p = bp[(size_t) b];
        p.used   = apvts.getRawParameterValue (pid (b, "used"));
        p.on     = apvts.getRawParameterValue (pid (b, "on"));
        p.type   = apvts.getRawParameterValue (pid (b, "type"));
        p.freq   = apvts.getRawParameterValue (pid (b, "freq"));
        p.gain   = apvts.getRawParameterValue (pid (b, "gain"));
        p.q      = apvts.getRawParameterValue (pid (b, "q"));
        p.slope  = apvts.getRawParameterValue (pid (b, "slope"));
        p.stereo = apvts.getRawParameterValue (pid (b, "stereo"));
        p.dyn    = apvts.getRawParameterValue (pid (b, "dyn"));
        p.thr    = apvts.getRawParameterValue (pid (b, "thr"));
        dynGainDb[(size_t) b].store (0.0f);
    }
    outGain      = apvts.getRawParameterValue ("output");
    gainScale    = apvts.getRawParameterValue ("scale");
    analyzerMode = apvts.getRawParameterValue ("analyzer");
    displayRange = apvts.getRawParameterValue ("range");
}

bool PrismEQProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    return out == layouts.getMainInputChannelSet();
}

void PrismEQProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    currentSampleRate.store (sampleRate);
    atkCoef = std::exp (-1.0 / (0.005 * sr));
    relCoef = std::exp (-1.0 / (0.080 * sr));
    for (auto& s : bands) { s.reset(); s.active = false; }
    outSmooth.reset (sampleRate, 0.05);
    outSmooth.setCurrentAndTargetValue (Decibels::decibelsToGain (outGain->load()));
}

void PrismEQProcessor::pushAnalyzer (AnalyzerFifo& f, const float* L, const float* R, int n)
{
    float tmp[512];
    for (int start = 0; start < n; start += 512)
    {
        const int len = jmin (512, n - start);
        for (int i = 0; i < len; ++i)
            tmp[i] = R != nullptr ? 0.5f * (L[start + i] + R[start + i]) : L[start + i];
        f.push (tmp, len);
    }
}

void PrismEQProcessor::processBand (int b, float* l, float* r, int len, float scale, double a)
{
    auto& p = bp[(size_t) b];
    auto& st = bands[(size_t) b];

    if (p.used->load() < 0.5f || p.on->load() < 0.5f)
    {
        if (st.active) { st.active = false; dynGainDb[(size_t) b].store (0.0f); }
        return;
    }

    const int type = (int) p.type->load(), slope = (int) p.slope->load(), mode = (int) p.stereo->load();
    const double tf = p.freq->load(), tg = p.gain->load() * scale, tq = p.q->load();
    bool redesign = false;

    if (! st.active || type != st.type || slope != st.slope || mode != st.mode)
    {
        st.reset();
        st.freq = tf; st.gain = tg; st.q = tq;
        st.type = type; st.slope = slope; st.mode = mode;
        st.active = true;
        redesign = true;
    }
    else
    {
        if (std::abs (std::log (tf / st.freq)) > 1e-5) { st.freq *= std::pow (tf / st.freq, a); redesign = true; }
        if (std::abs (tg - st.gain) > 1e-4)             { st.gain += (tg - st.gain) * a;        redesign = true; }
        if (std::abs (std::log (tq / st.q)) > 1e-5)     { st.q *= std::pow (tq / st.q, a);       redesign = true; }
    }

    const bool stereo = r != nullptr;
    auto detIn = [mode, stereo] (float lv, float rv) -> double
    {
        if (! stereo) return lv;
        switch (mode)
        {
            case eq::LeftOnly:  return lv;
            case eq::RightOnly: return rv;
            case eq::SideOnly:  return 0.5 * (lv - rv);
            default:            return 0.5 * (lv + rv);
        }
    };

    // ---- dynamic EQ ----
    double dyn = 0.0;
    const double range = p.dyn->load() * scale;
    if (eq::hasGain (type) && std::abs (range) > 0.05)
    {
        const auto det = eq::design (eq::BandPass, st.freq, 0.0, type == eq::Bell ? st.q : 0.7, 0, sr).s[0];
        for (int i = 0; i < len; ++i)
        {
            const double x = detIn (l[i], stereo ? r[i] : l[i]);
            const double y = det.b0 * x + st.dz[0];
            st.dz[0] = det.b1 * x - det.a1 * y + st.dz[1];
            st.dz[1] = det.b2 * x - det.a2 * y;
            const double ay = std::abs (y);
            st.env = ay > st.env ? atkCoef * st.env + (1.0 - atkCoef) * ay
                                 : relCoef * st.env + (1.0 - relCoef) * ay;
        }
        const double envDb = 20.0 * std::log10 (st.env + 1e-9);
        const double over = std::max (0.0, envDb - (double) p.thr->load());
        dyn = std::copysign (std::min (std::abs (range), over), range);
    }
    else
    {
        st.env = 0.0;
        st.dz[0] = st.dz[1] = 0.0;
    }

    if (std::abs (dyn - st.designedDyn) > 1e-3) redesign = true;
    dynGainDb[(size_t) b].store ((float) dyn);

    if (redesign)
    {
        st.cas = eq::design (type, st.freq, st.gain + dyn, st.q, slope, sr);
        st.designedDyn = dyn;
    }

    // ---- filtering ----
    const auto& c = st.cas;
    auto* z0 = st.z[0];
    auto* z1 = st.z[1];

    if (! stereo)
    {
        if (mode == eq::RightOnly || mode == eq::SideOnly) return;
        for (int i = 0; i < len; ++i) l[i] = (float) eq::run (c, z0, l[i]);
        return;
    }

    switch (mode)
    {
        case eq::LeftOnly:
            for (int i = 0; i < len; ++i) l[i] = (float) eq::run (c, z0, l[i]);
            break;
        case eq::RightOnly:
            for (int i = 0; i < len; ++i) r[i] = (float) eq::run (c, z1, r[i]);
            break;
        case eq::MidOnly:
            for (int i = 0; i < len; ++i)
            {
                const double m = eq::run (c, z0, 0.5 * (l[i] + r[i])), s = 0.5 * (l[i] - r[i]);
                l[i] = (float) (m + s); r[i] = (float) (m - s);
            }
            break;
        case eq::SideOnly:
            for (int i = 0; i < len; ++i)
            {
                const double m = 0.5 * (l[i] + r[i]), s = eq::run (c, z1, 0.5 * (l[i] - r[i]));
                l[i] = (float) (m + s); r[i] = (float) (m - s);
            }
            break;
        default:
            for (int i = 0; i < len; ++i)
            {
                l[i] = (float) eq::run (c, z0, l[i]);
                r[i] = (float) eq::run (c, z1, r[i]);
            }
            break;
    }
}

void PrismEQProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);

    const int nch = jmin (2, buffer.getNumChannels());
    if (nch == 0 || n == 0) return;

    float* L = buffer.getWritePointer (0);
    float* R = nch > 1 ? buffer.getWritePointer (1) : nullptr;

    const bool analyze = analyzerActive.load();
    if (analyze) pushAnalyzer (preFifo, L, R, n);

    const float scale = gainScale->load() * 0.01f;
    const double smoothA = 1.0 - std::exp (-(double) kSub / (sr * 0.015));

    for (int start = 0; start < n; start += kSub)
    {
        const int len = jmin (kSub, n - start);
        for (int b = 0; b < kNumBands; ++b)
            processBand (b, L + start, R != nullptr ? R + start : nullptr, len, scale, smoothA);
    }

    outSmooth.setTargetValue (Decibels::decibelsToGain (outGain->load()));
    if (outSmooth.isSmoothing() || std::abs (outSmooth.getCurrentValue() - 1.0f) > 1e-6f)
        outSmooth.applyGain (buffer, n);

    if (analyze) pushAnalyzer (postFifo, L, R, n);
}

void PrismEQProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PrismEQProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* PrismEQProcessor::createEditor() { return new PrismEQEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PrismEQProcessor(); }
