#pragma once

// What a user does to duck a band with a kick: route the kick to the sidechain, click "Dynamique",
// choose "Sidechain". The band must go down on every kick without touching anything else.
#include "GestureCheck.h"

namespace sidechain
{
template <typename T>
inline T* findButton (juce::Component& c, const juce::String& text)
{
    if (auto* b = dynamic_cast<T*> (&c)) if (b->getButtonText() == text) return b;
    for (auto* child : c.getChildren()) if (auto* b = findButton<T> (*child, text)) return b;
    return nullptr;
}
inline juce::ComboBox* findBox (juce::Component& c, const juce::String& item)
{
    if (auto* b = dynamic_cast<juce::ComboBox*> (&c))
        for (int i = 0; i < b->getNumItems(); ++i) if (b->getItemText (i) == item) return b;
    for (auto* child : c.getChildren()) if (auto* b = findBox (*child, item)) return b;
    return nullptr;
}
inline bool showsText (juce::Component& c, const juce::String& text)
{
    if (auto* l = dynamic_cast<juce::Label*> (&c)) if (l->isVisible() && l->getText().contains (text)) return true;
    for (auto* child : c.getChildren()) if (child->isVisible() && showsText (*child, text)) return true;
    return false;
}

struct Session
{
    PrismEQProcessor proc;
    std::unique_ptr<juce::AudioProcessorEditor> ed;
    EQDisplay* display = nullptr;
    juce::int64 pos = 0;
    juce::Random rnd { 7 };
    float kickLevel = 0.8f;
    bool kickOn = true;
    float deepest = 0, shallowest = -100;     // dynamic correction of band 1 over the last play()

    explicit Session (bool withSidechain = true)
    {
        if (withSidechain)
        {
            auto l = proc.getBusesLayout();
            l.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
            proc.setBusesLayout (l);
        }
        proc.setRateAndBufferSizeDetails (48000.0, 512);
        proc.prepareToPlay (48000.0, 512);
        ed.reset (proc.createEditor());
        ed->setVisible (true);
        display = gestures::findDisplay (*ed);
    }

    void band (float freq)
    {
        auto set = [this] (const char* n, float v) { auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (0, n)); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        set ("freq", freq); set ("gain", 0.0f); set ("used", 1.0f);
        display->selectOnly (0);
    }

    // two kicks per second (55 Hz, short) on the sidechain, soft noise on the track
    void play (double seconds)
    {
        juce::MidiBuffer midi;
        deepest = 0; shallowest = -100;
        const int blocks = (int) (seconds * 48000.0 / 512.0);
        for (int b = 0; b < blocks; ++b)
        {
            juce::AudioBuffer<float> buf (juce::jmax (proc.getTotalNumInputChannels(), proc.getTotalNumOutputChannels()), 512);
            for (int i = 0; i < 512; ++i, ++pos)
            {
                const double t = std::fmod ((double) pos / 48000.0, 0.5);
                const float kick = kickOn ? kickLevel * (float) (std::exp (-t * 25.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 55.0 * t)) : 0.0f;
                const float noise = (rnd.nextFloat() - 0.5f) * 0.1f;
                for (int c = 0; c < buf.getNumChannels(); ++c) buf.setSample (c, i, c < 2 ? noise : kick);
            }
            proc.processBlock (buf, midi);
            const float d = proc.dynGainDb[0].load();
            deepest = juce::jmin (deepest, d);
            shallowest = juce::jmax (shallowest, d);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);     // 10.7 ms of audio: real time
        }
    }

    void clickDynamic()        { findButton<juce::ToggleButton> (*ed, "Dynamique")->setToggleState (true, juce::sendNotificationSync); }
    void chooseSource (int id) { findBox (*ed, "Sidechain")->setSelectedId (id, juce::sendNotificationSync); }
    juce::String result() const { return "descend a " + juce::String (deepest, 1) + " dB, remonte a " + juce::String (shallowest, 1) + " dB"; }
};

inline int run (const juce::File& pictures)
{
    int fails = 0;
    auto check = [&] (const char* name, bool ok, const juce::String& detail = {})
    {
        std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name << (detail.isNotEmpty() ? "  ->  " + detail : juce::String()) << std::endl;
        fails += ok ? 0 : 1;
    };
    std::cout << "== Sidechain : le kick fait descendre la bande, sans autre reglage ==" << std::endl;

    for (float f : { 60.0f, 250.0f, 1000.0f, 6000.0f })
    {
        Session s;
        s.band (f);
        s.play (0.6);
        s.clickDynamic();
        s.chooseSource (2);
        s.play (4.0);             // time to settle
        s.play (2.0);
        check (("Bande a " + juce::String ((int) f) + " Hz : clic Dynamique, choix Sidechain").toRawUTF8(), s.deepest < -5.0f && s.shallowest > -0.5f, s.result());
    }
#include "SidechainCheckMore.inc"
    std::cout << (fails == 0 ? "Sidechain : tout est bon" : "Sidechain : " + juce::String (fails) + " echec(s)") << std::endl;
    return fails == 0 ? 0 : 1;
}
} // namespace sidechain
