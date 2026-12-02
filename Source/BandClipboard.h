#pragma once

#include <juce_core/juce_core.h>
#include <map>
#include <vector>
#include "dsp/FilterDesign.h"

// Copy / paste of bands between PrismEQ instances (or projects) through the system
// clipboard, as a small XML text:
//   <PrismEQBands version="2"><BAND type="0" freq="1000" gain="3" .../></PrismEQBands>
// Only the per-band settings travel; pasted bands go into free slots of the target.
namespace bandclip
{
// Per-band parameter suffixes that are copied (the band's "used" flag is implied).
inline const std::vector<const char*>& fields()
{
    static const std::vector<const char*> f { "on", "type", "freq", "gain", "q", "slope", "stereo",
                                              "dyn", "thr", "dynon", "atk", "rel", "det", "src",
                                              "scauto", "scfreq", "scq", "specint" };
    return f;
}

using Band = std::map<juce::String, float>;   // suffix -> plain value

inline juce::String toText (const std::vector<Band>& bands)
{
    juce::XmlElement root ("PrismEQBands");
    root.setAttribute ("version", 2);   // 1: the slope was a step index
    for (const auto& b : bands)
    {
        auto* e = root.createNewChildElement ("BAND");
        for (const auto& [k, v] : b) e->setAttribute (k, v);
    }
    return root.toString (juce::XmlElement::TextFormat().singleLine().withoutHeader());
}

// Empty when the text is not PrismEQ bands (other clipboard content is ignored).
inline std::vector<Band> fromText (const juce::String& text)
{
    std::vector<Band> out;
    auto xml = juce::parseXML (text);
    if (xml == nullptr || ! xml->hasTagName ("PrismEQBands") || xml->getIntAttribute ("version") < 1) return out;
    for (auto* e : xml->getChildWithTagNameIterator ("BAND"))
    {
        Band b;
        for (auto* f : fields())
            if (e->hasAttribute (f)) b[f] = (float) e->getDoubleAttribute (f);
        if (xml->getIntAttribute ("version") < 2 && b.count ("slope") && b.count ("type"))
            b["slope"] = eq::isCut ((int) b["type"]) ? (float) eq::slopeFromIndex ((int) b["slope"]).db : 12.0f;
        if (b.count ("type") && b.count ("freq")) out.push_back (b);
    }
    return out;
}
} // namespace bandclip
