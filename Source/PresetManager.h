#pragma once

#include <juce_core/juce_core.h>
#include <vector>

// User presets: one XML file per preset (the plugin's saved state) in
// Documents/PrismEQ/Presets/<name>.prismeq. File operations only (no audio, no GUI),
// so it can be unit-tested on any folder.
class PresetManager
{
public:
    static constexpr const char* kExtension = ".prismeq";

    explicit PresetManager (juce::File folder = defaultFolder()) : dir (std::move (folder)) {}

    static juce::File defaultFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("PrismEQ").getChildFile ("Presets");
    }

    const juce::File& folder() const { return dir; }

    // Names usable as file names: forbidden characters removed, trimmed, max 64 chars.
    static juce::String sanitise (const juce::String& name)
    {
        return juce::File::createLegalFileName (name.trim()).trim().substring (0, 64);
    }

    juce::StringArray list() const
    {
        juce::StringArray names;
        for (const auto& f : dir.findChildFiles (juce::File::findFiles, false, juce::String ("*") + kExtension))
            names.add (f.getFileNameWithoutExtension());
        names.sortNatural();
        return names;
    }

    bool exists (const juce::String& name) const { return fileFor (name).existsAsFile(); }

    // Overwrites an existing preset of the same name.
    bool save (const juce::String& name, const juce::XmlElement& state) const
    {
        const auto clean = sanitise (name);
        if (clean.isEmpty() || ! dir.createDirectory()) return false;
        return state.writeTo (fileFor (clean));
    }

    std::unique_ptr<juce::XmlElement> load (const juce::String& name) const
    {
        return juce::XmlDocument::parse (fileFor (name));
    }

    bool rename (const juce::String& from, const juce::String& to) const
    {
        const auto clean = sanitise (to);
        if (clean.isEmpty() || ! exists (from) || (exists (clean) && clean != from)) return false;
        return fileFor (from).moveFileTo (fileFor (clean));
    }

    // Moves the file to the system trash (recoverable) rather than deleting it outright.
    bool remove (const juce::String& name) const
    {
        const auto f = fileFor (name);
        return f.existsAsFile() && (f.moveToTrash() || f.deleteFile());
    }

private:
    juce::File fileFor (const juce::String& name) const { return dir.getChildFile (sanitise (name) + kExtension); }
    juce::File dir;
};

// Factory presets: original starting points (generic mixing moves), applied band by band.
namespace factory
{
struct Band
{
    int type; float freq, gain, q; int slope = 1;
    bool dyn = false; float range = 0, threshold = -30, attackMs = 5, releaseMs = 80;
};

struct Preset
{
    const char* name;
    std::vector<Band> bands;
};

// Index 0 is "Initialiser" (every parameter back to its default).
const std::vector<Preset>& presets();
}
