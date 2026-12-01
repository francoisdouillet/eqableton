#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"

// Developer tool, inactive in normal use.
// When the environment variable PRISMEQ_SNAPSHOT is set to a .png path (standalone app),
// the editor sets up a few demo bands (only if the plugin is empty), renders itself to
// that file after 2 s, and quits. Used to check the layout without a DAW.
class DevSnapshot : private juce::Timer
{
public:
    DevSnapshot (juce::Component& editorToCapture, PrismEQProcessor& p, std::function<void()> selectDemoBand)
        : editor (editorToCapture), proc (p), select (std::move (selectDemoBand))
    {
        path = juce::SystemStats::getEnvironmentVariable ("PRISMEQ_SNAPSHOT", {});
        // never inside a DAW: only the standalone app or the off-screen snapshot tool
        const bool devHost = p.wrapperType == juce::AudioProcessor::wrapperType_Standalone
                          || p.wrapperType == juce::AudioProcessor::wrapperType_Undefined;
        if (path.isNotEmpty() && devHost)
        {
            setupDemo();
            startTimer (2000);
        }
    }

private:
    void setParam (int b, const char* n, float v)
    {
        if (auto* p = proc.apvts.getParameter (PrismEQProcessor::pid (b, n)))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    }

    void setupDemo()
    {
        for (auto& b : proc.bp) if (b.used->load() > 0.5f) return;   // never touch a real session
        struct Demo { int type; float f, g, q; bool dyn; };
        const Demo demo[] = { { eq::LowCut, 40, 0, 0.7f, false }, { eq::Bell, 220, -4, 1.4f, false },
                              { eq::Bell, 2500, 3, 2.0f, true }, { eq::HighShelf, 9000, 2.5f, 0.7f, false } };
        for (int b = 0; b < 4; ++b)
        {
            setParam (b, "type", (float) demo[b].type); setParam (b, "freq", demo[b].f);
            setParam (b, "gain", demo[b].g); setParam (b, "q", demo[b].q);
            setParam (b, "dynon", demo[b].dyn ? 1.0f : 0.0f); setParam (b, "dyn", demo[b].dyn ? -6.0f : 0.0f);
            setParam (b, "src", demo[b].dyn ? 1.0f : 0.0f);
            if (demo[b].dyn) { setParam (b, "scauto", 0.0f); setParam (b, "scfreq", 5000.0f); }
            // PRISMEQ_SNAPSHOT_SPECTRAL: the dynamic band in Spectral mode, listening around the 2.5 kHz bursts
            if (demo[b].dyn && juce::SystemStats::getEnvironmentVariable ("PRISMEQ_SNAPSHOT_SPECTRAL", {}).isNotEmpty())
            {
                setParam (b, "det", 2.0f); setParam (b, "scfreq", 2500.0f); setParam (b, "scq", 0.7f);
                setParam (b, "thr", -40.0f); setParam (b, "dyn", -12.0f);
            }
            setParam (b, "used", 1.0f);
        }
        if (select) select();
    }

    void timerCallback() override
    {
        stopTimer();
        const auto img = editor.createComponentSnapshot (editor.getLocalBounds(), true, 1.0f);
        juce::File f (path);
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (img, out);
        out.flush();
        if (juce::JUCEApplicationBase::isStandaloneApp()) juce::JUCEApplicationBase::quit();
    }

    juce::Component& editor;
    PrismEQProcessor& proc;
    std::function<void()> select;
    juce::String path;
};
