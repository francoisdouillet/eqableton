#include "Parameters.h"
#include "dsp/FilterDesign.h"

using namespace juce;

namespace params
{
namespace
{
NormalisableRange<float> logRange (float lo, float hi)
{
    return { lo, hi,
             [] (float s, float e, float n) { return s * std::pow (e / s, n); },
             [] (float s, float e, float v) { return std::log (v / s) / std::log (e / s); },
             [] (float s, float e, float v) { return jlimit (s, e, v); } };
}

// Up to state version 8 the slope was a choice of 9 steps; it keeps its identifier and each step its
// place in the host's range (see slopeFromNorm).
NormalisableRange<float> slopeRange()
{
    return { 6.0f, (float) eq::kBrickwallDb,
             [] (float, float, float n) { return (float) eq::slopeFromNorm (n); },
             [] (float, float, float v) { return (float) eq::slopeToNorm (v); },
             [] (float, float, float v) { return v > 108.0f ? (float) eq::kBrickwallDb : jlimit (6.0f, 96.0f, std::round (v * 10.0f) / 10.0f); } };
}

String freqText (float v, int)
{
    return v < 1000.0f ? (v < 100.0f ? String (v, 1) : String (roundToInt (v))) + " Hz" : String (v / 1000.0f, v < 10000.0f ? 2 : 1) + " kHz";
}
// Accepts "1200", "1200 Hz", "1.2k", "1.2 kHz", "1,2 khz" (French decimal comma)
float freqFromText (const String& text)
{
    const auto t = text.trim().toLowerCase().replaceCharacter (',', '.');
    const float v = t.getFloatValue();
    return t.containsChar ('k') ? v * 1000.0f : v;
}
float numberFromText (const String& text) { return text.trim().replaceCharacter (',', '.').getFloatValue(); }

String dbText (float v, int)  { return (v > 0.0f ? "+" : "") + String (v, 1) + " dB"; }
String qText (float v, int)   { return String (v, v < 10.0f ? 2 : 1); }
String slopeText (float v, int)
{
    return v > 108.0f ? String ("Brickwall") : (std::abs (v - std::round (v)) < 0.05f ? String (roundToInt (v)) : String (v, 1)) + " dB/oct";
}
float slopeTextToValue (const String& text)
{
    return text.trim().startsWithIgnoreCase ("br") ? (float) eq::kBrickwallDb : text.trim().replaceCharacter (',', '.').getFloatValue();
}
String pctText (float v, int) { return String (roundToInt (v)) + " %"; }
String msText (float v, int)  { return v < 10.0f ? String (v, 1) + " ms" : v < 1000.0f ? String (roundToInt (v)) + " ms" : String (v / 1000.0f, 2) + " s"; }
// Accepts "20", "20 ms", "1.5 s"
float msFromText (const String& text)
{
    const auto t = text.trim().toLowerCase().replaceCharacter (',', '.');
    const float v = t.getFloatValue();
    return (t.endsWithChar ('s') && ! t.endsWith ("ms")) ? v * 1000.0f : v;
}
} // namespace

const StringArray& detectNames()
{
    static const StringArray t { String::fromUTF8 ("Crête"), "RMS", "Spectral" };   // Spectral = per-frequency (STFT)
    return t;
}

const StringArray& sourceNames()
{
    static const StringArray t { "Piste", "Sidechain" };
    return t;
}

const StringArray& phaseModeNames()
{
    static const StringArray t { String::fromUTF8 ("Zéro latence"), String::fromUTF8 ("Naturelle"), String::fromUTF8 ("Linéaire") };
    return t;
}

const StringArray& linearResNames()
{
    // FIR length 4096 / 8192 / 16384 -> latency 2048 / 4096 / 8192 samples
    static const StringArray t { "Basse", "Moyenne", "Haute" };
    return t;
}

const StringArray& characterNames()
{
    static const StringArray t { "Propre", "Doux", "Chaud" };   // eq::Character::Mode order
    return t;
}

const StringArray& typeNames()
{
    static const StringArray t { String::fromUTF8 ("Cloche"), String::fromUTF8 ("Shelf grave"), String::fromUTF8 ("Coupe-bas"),
                                 String::fromUTF8 ("Shelf aigu"), String::fromUTF8 ("Coupe-haut"), String::fromUTF8 ("Notch"),
                                 String::fromUTF8 ("Passe-bande"), String::fromUTF8 ("Tilt"), String::fromUTF8 ("Passe-tout (phase)"), String::fromUTF8 ("Tilt plat") };
    return t;
}

const StringArray& slopeNames()
{
    static const StringArray t { "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct", "72 dB/oct", "96 dB/oct", "Brickwall" };
    return t;
}

const StringArray& stereoNames()
{
    static const StringArray t { String::fromUTF8 ("Stéréo"), String::fromUTF8 ("Gauche"), String::fromUTF8 ("Droite"),
                                 String::fromUTF8 ("Mid"), String::fromUTF8 ("Side") };
    return t;
}

AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "output", 1 }, "Sortie", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (dbText).withValueFromStringFunction (numberFromText)));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "scale", 1 }, "Echelle de gain", NormalisableRange<float> (0.0f, 200.0f, 0.1f), 100.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (pctText).withValueFromStringFunction (numberFromText)));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "analyzer", 1 }, "Analyseur", StringArray { "Off", "Pre", "Post", "Pre + Post" }, 3));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "range", 1 }, "Echelle affichage", StringArray { "3 dB", "6 dB", "12 dB", "30 dB" }, 2));
    // Added in state version 2
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { "input", 2 }, "Entree", NormalisableRange<float> (-24.0f, 24.0f, 0.01f), 0.0f,
                                                       AudioParameterFloatAttributes().withStringFromValueFunction (dbText).withValueFromStringFunction (numberFromText)));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "bypass", 2 }, "Bypass", false));
    // Added in state version 4
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "autogain", 4 }, "Gain auto", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { "invert", 4 }, "Phase inversee", false));
    // Added in state version 5
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "phasemode", 5 }, "Mode de phase", phaseModeNames(), 0));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "linres", 5 }, "Resolution phase lineaire", linearResNames(), 1));
    // Added in state version 8: analog-style coloration of the EQ correction
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { "character", 8 }, "Caractere", characterNames(), 0));

    for (int b = 0; b < kNumBands; ++b)
    {
        const String n = "Bande " + String (b + 1) + " ";
        auto g = std::make_unique<AudioProcessorParameterGroup> ("band" + String (b), "Bande " + String (b + 1), "|");
        const float defFreq = 30.0f * std::pow (500.0f, (float) b / (float) (kNumBands - 1));

        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, "used"), 1 }, n + "Existe", false));
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, "on"), 1 }, n + "On", true));
        g->addChild (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, "type"), 1 }, n + "Type", typeNames(), 0));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "freq"), 1 }, n + "Frequence", logRange (10.0f, 30000.0f), defFreq,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (freqText).withValueFromStringFunction (freqFromText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "gain"), 1 }, n + "Gain", NormalisableRange<float> (-30.0f, 30.0f, 0.01f), 0.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (dbText).withValueFromStringFunction (numberFromText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "q"), 1 }, n + "Q", logRange (0.025f, 40.0f), 1.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (qText).withValueFromStringFunction (numberFromText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "slope"), 1 }, n + "Pente", slopeRange(), 12.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (slopeText).withValueFromStringFunction (slopeTextToValue)));
        g->addChild (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, "stereo"), 1 }, n + "Stereo", stereoNames(), 0));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "dyn"), 1 }, n + "Plage dynamique", NormalisableRange<float> (-30.0f, 30.0f, 0.01f), 0.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (dbText).withValueFromStringFunction (numberFromText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "thr"), 1 }, n + "Seuil", NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -30.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (dbText).withValueFromStringFunction (numberFromText)));
        // Added in state version 3 (dynamic EQ)
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, "dynon"), 3 }, n + "Dynamique", false));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "atk"), 3 }, n + "Attaque", logRange (0.1f, 500.0f), 5.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (msText).withValueFromStringFunction (msFromText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "rel"), 3 }, n + "Relachement", logRange (5.0f, 5000.0f), 80.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (msText).withValueFromStringFunction (msFromText)));
        g->addChild (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, "det"), 3 }, n + "Detection", detectNames(), 0));
        g->addChild (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, "src"), 3 }, n + "Source", sourceNames(), 0));
        // Added in state version 6: detector ("side-chain") filter, automatic or manual
        g->addChild (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, "scauto"), 6 }, n + "Filtre detecteur auto", true));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "scfreq"), 6 }, n + "Filtre detecteur frequence", logRange (20.0f, 20000.0f), 1000.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (freqText).withValueFromStringFunction (freqFromText)));
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "scq"), 6 }, n + "Filtre detecteur Q", logRange (0.1f, 10.0f), 1.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (qText).withValueFromStringFunction (numberFromText)));
        // Added in state version 7: spectral dynamics intensity (share of the overshoot that is corrected)
        g->addChild (std::make_unique<AudioParameterFloat> (ParameterID { bandId (b, "specint"), 7 }, n + "Intensite spectrale", NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
                                                            AudioParameterFloatAttributes().withStringFromValueFunction (pctText).withValueFromStringFunction (numberFromText)));
        layout.add (std::move (g));
    }
    return layout;
}

void BandParams::attach (AudioProcessorValueTreeState& s, int band)
{
    used   = s.getRawParameterValue (bandId (band, "used"));
    on     = s.getRawParameterValue (bandId (band, "on"));
    type   = s.getRawParameterValue (bandId (band, "type"));
    freq   = s.getRawParameterValue (bandId (band, "freq"));
    gain   = s.getRawParameterValue (bandId (band, "gain"));
    q      = s.getRawParameterValue (bandId (band, "q"));
    slope  = s.getRawParameterValue (bandId (band, "slope"));
    stereo = s.getRawParameterValue (bandId (band, "stereo"));
    dyn    = s.getRawParameterValue (bandId (band, "dyn"));
    thr    = s.getRawParameterValue (bandId (band, "thr"));
    dynOn  = s.getRawParameterValue (bandId (band, "dynon"));
    atk    = s.getRawParameterValue (bandId (band, "atk"));
    rel    = s.getRawParameterValue (bandId (band, "rel"));
    det    = s.getRawParameterValue (bandId (band, "det"));
    src    = s.getRawParameterValue (bandId (band, "src"));
    scAuto = s.getRawParameterValue (bandId (band, "scauto"));
    scFreq = s.getRawParameterValue (bandId (band, "scfreq"));
    scQ    = s.getRawParameterValue (bandId (band, "scq"));
    specInt = s.getRawParameterValue (bandId (band, "specint"));
}
} // namespace params
