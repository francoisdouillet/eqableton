#pragma once

// The built-in user guide: complete, searchable, and in step with the plugin. Off-screen.
#include "SidechainCheck.h"
#include "../Source/gui/HelpPanel.h"

namespace help
{
inline HelpPanel* findHelp (juce::Component& c)
{
    if (auto* h = dynamic_cast<HelpPanel*> (&c)) return h;
    for (auto* child : c.getChildren()) if (auto* h = findHelp (*child)) return h;
    return nullptr;
}

inline int run (const juce::File& pictures)
{
    int fails = 0;
    auto check = [&] (const char* name, bool ok, const juce::String& detail = {})
    {
        std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name << (detail.isNotEmpty() ? "  ->  " + detail : juce::String()) << std::endl;
        fails += ok ? 0 : 1;
    };
    std::cout << "== Mode d'emploi dans le plugin ==" << std::endl;
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };

    sidechain::Session s;
    s.band (1000.0f);
    auto* h = findHelp (*s.ed);
    auto* btn = sidechain::findButton<juce::TextButton> (*s.ed, "?");
    check ("Bouton ? present, aide fermee au depart", h != nullptr && btn != nullptr && ! h->isVisible());
    if (h == nullptr || btn == nullptr) return 1;
    auto picture = [&] (const char* name)
    {
        if (pictures == juce::File()) return;
        juce::Image img (juce::Image::ARGB, s.ed->getWidth(), s.ed->getHeight(), true, juce::SoftwareImageType());
        { juce::Graphics g (img); s.ed->paintEntireComponent (g, true); }
        auto f = pictures.getChildFile (juce::String (name) + ".png"); f.deleteFile();
        juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (img, out);
    };

    btn->onClick();
    check ("Le bouton ouvre l'aide", h->isVisible());
    picture ("14-aide");

    const auto& ch = h->getChapters();
    check ("Tous les chapitres sont lus", ch.size() >= 15, juce::String ((int) ch.size()));
    bool ok = true; juce::String bad;
    juce::String all;
    for (auto& c : ch)
    {
        if (c.blocks.empty()) { ok = false; bad = c.title; }
        all << c.title << "\n";
        for (auto& b : c.blocks)
        {
            all << b.text << " " << b.detail << "\n";
            if (b.text.contains ("|") || b.text.startsWith ("#") || (b.text + b.detail).replace ("**", "").contains ("*")) { ok = false; bad = b.text; }
        }
    }
    check ("Aucun reste de mise en forme dans le texte", ok, bad);

    // every choice the interface offers is explained
    juce::StringArray missing;
    auto need = [&] (const juce::StringArray& names) { for (auto& n : names) if (! all.contains (n)) missing.add (n); };
    need (params::typeNames()); need (params::stereoNames()); need (params::detectNames()); need (params::phaseModeNames()); need (params::characterNames()); need (params::linearResNames());
    for (auto* n : { "Pistes", "Match", "Dessiner", "Presets", "Taille", "Geler", "Réglages", "Bypass", "Gain auto", "Échelle gain", "Entrée", "Sortie", "Solo", "Supprimer",
                     "Plage", "Seuil", "Attaque", "Relâchement", "Caler", "Filtre…", "Sidechain", "Brickwall", "F1" }) need ({ u8 (n) });
    for (auto& p : factory::presets()) need ({ u8 (p.name) });
    check ("Tous les choix et boutons de l'interface sont expliques", missing.isEmpty(), missing.joinIntoString (", "));

    for (auto* w : { "kick", "LATENCE", "echelle", "Échelle", "sidechain", "ronflette", "gain auto" })
    {
        h->search (u8 (w));
        check ((u8 ("Recherche « ") + u8 (w) + u8 (" »")).toRawUTF8(), h->numResults() > 0, juce::String (h->numResults()) + " passages");
    }
    h->search ("kick");
    picture ("15-aide-recherche");
    h->search ("zzzz");
    check ("Recherche sans resultat : pas d'erreur", h->numResults() == 0);
    picture ("16-aide-rien");
    h->search ("");

    for (int i = 0; i < (int) ch.size(); ++i) { h->showChapter (i); picture (("aide-" + juce::String (i + 1)).toRawUTF8()); }
    s.ed->setSize (1000, 560);
    h->showChapter (3);
    picture ("17-aide-petite");

    h->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
    check ("Echap ferme l'aide", ! h->isVisible());
    s.ed->keyPressed (juce::KeyPress (juce::KeyPress::F1Key));
    check ("F1 l'ouvre", h->isVisible());
    h->keyPressed (juce::KeyPress (juce::KeyPress::F1Key));
    check ("... et la referme", ! h->isVisible());
    picture ("18-petite-fenetre");

    std::cout << (fails == 0 ? "Aide : tout est bon" : "Aide : " + juce::String (fails) + " echec(s)") << std::endl;
    return fails == 0 ? 0 : 1;
}
} // namespace help
