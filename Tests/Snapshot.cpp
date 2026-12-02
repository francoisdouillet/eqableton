// Off-screen snapshot of the PrismEQ window (developer tool).
// Builds the processor + editor in memory, never puts a window on screen, and writes a PNG.
//   set PRISMEQ_SNAPSHOT=<full path of out.png>, then run: PrismEQSnapshot [phaseMode 0|1|2]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "GestureCheck.h"
#include "TracksCheck.h"
#include "SidechainCheck.h"
#include "HelpCheck.h"
#include <iostream>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc > 1 && juce::String (argv[1]) == "gestures")
    {
        const auto pictures = argc > 2 ? juce::File (juce::String (argv[2])) : juce::File();
        const int a = gestures::run (pictures), b = tracks::run (pictures), c = sidechain::run (pictures), e = help::run (pictures);
        return a != 0 || b != 0 || c != 0 || e != 0 ? 1 : 0;
    }
    const juce::File out (juce::SystemStats::getEnvironmentVariable ("PRISMEQ_SNAPSHOT", {}));
    if (out.getFullPathName().isEmpty()) { std::cout << "set PRISMEQ_SNAPSHOT to the output .png path" << std::endl; return 1; }
    out.deleteFile();

    // optional 2nd argument "sc": feed audio with a pulsing sidechain while the GUI runs
    const bool withAudio = argc > 2 && juce::String (argv[2]) == "sc";

    PrismEQProcessor proc;
    if (withAudio)
    {
        auto layout = proc.getBusesLayout();
        layout.inputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        proc.setBusesLayout (layout);
    }
    if (argc > 1)
        if (auto* p = proc.apvts.getParameter ("phasemode"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::String (argv[1]).getIntValue()));
    if (argc > 3) proc.apvts.state.setProperty ("uiScale", juce::String (argv[3]).getIntValue(), nullptr);   // 3rd arg: interface scale %
    proc.setRateAndBufferSizeDetails (48000.0, 1024);
    proc.prepareToPlay (48000.0, 1024);

    // DevSnapshot (inside the editor) sets up demo bands and renders the PNG after 2 s
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setVisible (true);   // visible as a component, but never added to the desktop

    juce::Random rnd (1);
    juce::AudioBuffer<float> buf (juce::jmax (proc.getTotalNumInputChannels(), proc.getTotalNumOutputChannels()), 1024);
    juce::MidiBuffer midi;
    double t = 0.0, pink = 0.0;
    for (int i = 0; i < 400 && ! out.existsAsFile(); ++i)
    {
        if (withAudio)
        {
            // main: soft noise; sidechain: 2.5 kHz bursts twice per second (a "bass note" hitting the band)
            for (int s = 0; s < 1024; ++s, t += 1.0 / 48000.0)
            {
                pink = 0.97 * pink + 0.03 * (rnd.nextDouble() * 2.0 - 1.0);
                const float mainV = (float) (pink * 1.2);
                const double ph = std::fmod (t, 0.5);
                const float burst = (float) (0.7 * std::exp (-ph * 12.0) * std::sin (2.0 * juce::MathConstants<double>::pi * 2500.0 * t));
                for (int c = 0; c < buf.getNumChannels(); ++c) buf.setSample (c, s, c < 2 ? mainV : burst);
            }
            proc.processBlock (buf, midi);
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (withAudio ? 20 : 100);
    }
    // drawing cost of one full frame in memory (software renderer: upper bound, no GPU involved)
    {
        juce::Image img (juce::Image::ARGB, ed->getWidth(), ed->getHeight(), true, juce::SoftwareImageType());
        double t0 = 0.0;
        for (int k = 0; k < 33; ++k)
        {
            if (k == 3) t0 = juce::Time::getMillisecondCounterHiRes();
            juce::Graphics g (img);
            ed->paintEntireComponent (g, true);
        }
        std::cout << "frame: " << (juce::Time::getMillisecondCounterHiRes() - t0) / 30.0 << " ms" << std::endl;
    }
    ed.reset();
    std::cout << (out.existsAsFile() ? "snapshot written" : "no snapshot") << std::endl;
    return out.existsAsFile() ? 0 : 1;
}
