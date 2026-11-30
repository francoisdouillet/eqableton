// Off-screen snapshot of the PrismEQ window (developer tool).
// Builds the processor + editor in memory, never puts a window on screen, and writes a PNG.
//   set PRISMEQ_SNAPSHOT=<full path of out.png>, then run: PrismEQSnapshot [phaseMode 0|1|2]
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include <iostream>

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File out (juce::SystemStats::getEnvironmentVariable ("PRISMEQ_SNAPSHOT", {}));
    if (out.getFullPathName().isEmpty()) { std::cout << "set PRISMEQ_SNAPSHOT to the output .png path" << std::endl; return 1; }
    out.deleteFile();

    PrismEQProcessor proc;
    proc.setPlayConfigDetails (2, 2, 48000.0, 512);
    if (argc > 1)
        if (auto* p = proc.apvts.getParameter ("phasemode"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) juce::String (argv[1]).getIntValue()));
    proc.prepareToPlay (48000.0, 512);

    // DevSnapshot (inside the editor) sets up demo bands and renders the PNG after 2 s
    std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
    ed->setVisible (true);   // visible as a component, but never added to the desktop

    for (int i = 0; i < 40 && ! out.existsAsFile(); ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
    ed.reset();
    std::cout << (out.existsAsFile() ? "snapshot written" : "no snapshot") << std::endl;
    return out.existsAsFile() ? 0 : 1;
}
