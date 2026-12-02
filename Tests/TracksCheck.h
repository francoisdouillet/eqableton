#pragma once

// Several PrismEQ instances in one process, like the tracks of a project: list, collisions, remote
// control, and instances that disappear while they are being looked at. Off-screen, no window.
#include "GestureCheck.h"

namespace tracks
{
inline int run (const juce::File& pictures)
{
    using Proc = PrismEQProcessor;
    constexpr double sr = 48000.0;
    constexpr int block = 512;
    const double twoPi = 2.0 * juce::MathConstants<double>::pi;

    int fails = 0;
    auto check = [&] (const char* name, bool ok, const juce::String& detail = {})
    {
        std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << name << (detail.isNotEmpty() ? "  ->  " + detail : juce::String()) << std::endl;
        fails += ok ? 0 : 1;
    };
    std::cout << "== Plusieurs PrismEQ dans le meme projet ==" << std::endl;

    auto make = [&] (const char* name)
    {
        auto p = std::make_unique<Proc>();
        p->setRateAndBufferSizeDetails (sr, block);
        p->prepareToPlay (sr, block);
        if (name != nullptr) p->setInstanceName (name);
        return p;
    };
    auto kick = make ("Kick"), bass = make ("Basse"), hat = make (nullptr);
    auto setParam = [] (Proc& p, const juce::String& id, float v) { auto* q = p.apvts.getParameter (id); q->setValueNotifyingHost (q->convertTo0to1 (v)); };

    check ("Nom automatique unique, nom choisi conserve", hat->getInstanceName() == "PrismEQ 3" && kick->getInstanceName() == "Kick", hat->getInstanceName());
    {
        juce::AudioProcessor::TrackProperties tp; tp.name = "Charley";
        hat->updateTrackProperties (tp);
        check ("Nom de la piste repris quand l'hote le donne", hat->getInstanceName() == "Charley", hat->getInstanceName());
        juce::MemoryBlock mb; kick->getStateInformation (mb);
        auto copy = make (nullptr); copy->setStateInformation (mb.getData(), (int) mb.getSize());
        check ("Nom choisi enregistre avec le projet", copy->getInstanceName() == "Kick", copy->getInstanceName());
        bass->loadStateXml (*kick->stateToXml());
        check ("Charger un preset d'une autre piste ne change pas le nom", bass->getInstanceName() == "Basse", bass->getInstanceName());
    }

    // sound: kick and bass meet at 90 Hz, the hat is alone around 8 kHz
    juce::int64 pos = 0;
    juce::MidiBuffer midi;
    auto play = [&] (int ms, bool withBass = true)
    {
        for (int t = 0; t < ms; t += 10)
        {
            auto feed = [&] (Proc* p, double f1, double a1, double f2, double a2)
            {
                if (p == nullptr) return;
                juce::AudioBuffer<float> b (juce::jmax (p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), block);
                for (int c = 0; c < b.getNumChannels(); ++c)
                    for (int i = 0; i < block; ++i)
                        b.setSample (c, i, (float) (a1 * std::sin (twoPi * f1 * (double) (pos + i) / sr) + a2 * std::sin (twoPi * f2 * (double) (pos + i) / sr)));
                p->processBlock (b, midi);
            };
            feed (kick.get(), 90, 0.4, 3000, 0.01);
            feed (bass.get(), 90, withBass ? 0.3 : 0.0, 400, withBass ? 0.1 : 0.0);
            feed (hat.get(), 8000, 0.05, 11000, 0.03);
            pos += block;
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        }
    };
    auto picture = [&] (juce::Component& c, const char* name)
    {
        juce::Image img (juce::Image::ARGB, c.getWidth(), c.getHeight(), true, juce::SoftwareImageType());
        { juce::Graphics g (img); c.paintEntireComponent (g, true); }
        if (pictures == juce::File()) return;
        pictures.createDirectory();
        auto f = pictures.getChildFile (juce::String (name) + ".png");
        f.deleteFile();
        juce::FileOutputStream out (f);
        juce::PNGImageFormat().writeImageToStream (img, out);
    };

    auto& watchers = kick->hub->watchers;
    std::unique_ptr<PrismEQEditor> ed (dynamic_cast<PrismEQEditor*> (kick->createEditorIfNeeded()));
    ed->setVisible (true);
    auto* d = gestures::findDisplay (*ed);
    play (200);
    check ("Panneau ferme : aucun spectre partage (cout nul)", watchers.load() == 0 && bass->sharedLevels()[0] <= -119.0f, juce::String (watchers.load()));

    d->setTracksOpen (true);
    play (2500);
    picture (*ed, "7-pistes");
    const auto rows = d->getTracksPanel().getRows();
    auto rowOf = [] (const std::vector<InstancePanel::Row>& r, const juce::String& n) { for (auto& x : r) if (x.name == n) return x; return InstancePanel::Row(); };
    check ("Liste : les 3 pistes, la piste actuelle en premier", rows.size() == 3 && rows[0].self && rows[0].name == "Kick", juce::String ((int) rows.size()));
    const auto rBass = rowOf (rows, "Basse"), rHat = rowOf (rows, "Charley");
    check ("Kick et Basse se genent vers 90 Hz", rBass.collision > 0.65f && std::abs (rBass.collisionFreq - 90.0) < 10.0,
           juce::String (rBass.collision, 2) + " a " + juce::String (rBass.collisionFreq, 0) + " Hz");
    check ("Kick et Charley ne se genent pas", rHat.collision < 0.1f && ! rHat.silent, juce::String (rHat.collision, 2));
    const auto& spots = d->collisionSpots();
    check ("Un marqueur, au nom de la piste genante", spots.size() == 1 && spots[0].name == "Basse" && std::abs (spots[0].freq - 90.0) < 15.0,
           juce::String ((int) spots.size()) + (spots.empty() ? juce::String() : " : " + spots[0].name + " " + juce::String (spots[0].freq, 0) + " Hz"));

    if (! spots.empty())
    {
        gestures::Mouse m { *d };
        const auto at = spots[0].box.getCentre();
        const float px3 = d->testGainToY (0.0) - d->testGainToY (3.0);
        m.move (at);
        picture (*ed, "8-marqueur");
        m.down (at); m.drag (at.translated (0, px3)); m.up (at.translated (0, px3));
        check ("Tirer le marqueur vers le bas : bande de -3 dB au bon endroit", kick->bp[0].used->load() > 0.5f && std::abs (kick->bp[0].gain->load() + 3.0f) < 0.15f
               && std::abs (kick->bp[0].freq->load() - 90.0f) < 15.0f, juce::String (kick->bp[0].freq->load(), 0) + " Hz " + juce::String (kick->bp[0].gain->load(), 1) + " dB");
    }

    play (5000, false);
    const auto quiet = rowOf (d->getTracksPanel().getRows(), "Basse");
    check ("Basse muette : la collision disparait, piste indiquee silencieuse", quiet.collision < 0.1f && quiet.silent && d->collisionSpots().empty(), juce::String (quiet.collision, 2));

    // bypass from the list
    d->getTracksPanel().onBypass (rBass.id, true);
    check ("Bypass d'une autre piste depuis la liste", bass->bypass->load() > 0.5f && kick->bypass->load() < 0.5f);
    d->getTracksPanel().onBypass (rBass.id, false);

    // ---- remote control ----
    d->getTracksPanel().onOpen (rBass.id);
    play (200);
    check ("Regler la Basse depuis la fenetre du Kick", ed->getRemote() != nullptr && &ed->getRemote()->getProcessor() == bass.get());
    if (auto* r = ed->getRemote())
    {
        auto* rd = gestures::findDisplay (*r);
        picture (*ed, "9-a-distance");
        gestures::Mouse m { *rd };
        const juce::Point<float> p (rd->testFreqToX (400.0), rd->testGainToY (0.0));
        const float px6 = rd->testGainToY (0.0) - rd->testGainToY (6.0);
        m.move (p); m.down (p); m.drag (p.translated (0, -px6)); m.up (p.translated (0, -px6));
        check ("... la bande va sur la Basse, pas sur le Kick", bass->bp[0].used->load() > 0.5f && std::abs (bass->bp[0].gain->load() - 6.0f) < 0.2f && kick->bp[1].used->load() < 0.5f,
               juce::String (bass->bp[0].gain->load(), 1) + " dB");
        bass->undo();
        check ("... et s'annule avec l'historique de la Basse", bass->bp[0].used->load() < 0.5f && kick->bp[0].used->load() > 0.5f);
    }

    // the bass's own window opens meanwhile: the remote view gives way
    bass->createEditorIfNeeded();
    check ("La vraie fenetre de la Basse s'ouvre : la vue a distance se ferme", ed->getRemote() == nullptr);
    ed->openRemote (rBass.id);
    check ("... et ne peut pas se rouvrir tant que cette fenetre existe", ed->getRemote() == nullptr);
    delete bass->getActiveEditor();

    // two windows want the same third instance
    ed->openRemote (rHat.id);
    std::unique_ptr<PrismEQEditor> ed2 (dynamic_cast<PrismEQEditor*> (bass->createEditorIfNeeded()));
    ed2->openRemote (rHat.id);
    check ("Deux fenetres veulent la meme piste : une seule la garde", ed->getRemote() == nullptr && ed2->getRemote() != nullptr);
    ed2->openRemote (rowOf (d->getTracksPanel().getRows(), "Kick").id);
    check ("Piste dont la fenetre est ouverte : refusee", ed2->getRemote() == nullptr || &ed2->getRemote()->getProcessor() != kick.get());
    ed2.reset();

    // ---- instances that disappear while somebody looks at them ----
    ed->openRemote (rBass.id);
    play (100);
    bass.reset();
    play (200);
    check ("Piste supprimee pendant qu'on la regle : retour a sa piste, sans plantage", ed->getRemote() == nullptr && d->getTracksPanel().getRows().size() == 2,
           juce::String ((int) d->getTracksPanel().getRows().size()) + " pistes");
    d->getTracksPanel().onFocus (rHat.id);
    picture (*ed, "10-comparer");
    juce::Thread::launch ([h = hat.release()] { delete h; });      // some hosts delete plugins on another thread
    play (400);
    check ("Piste supprimee depuis un autre fil pendant la comparaison", d->getTracksPanel().getRows().size() == 1);
    picture (*ed, "11-seul");
    d->getTracksPanel().onOpen (rBass.id);                         // a click that arrives too late
    play (50);
    check ("Clic sur une piste deja disparue : ignore", ed->getRemote() == nullptr);

    ed.reset();
    check ("Fenetre fermee : plus aucun partage", watchers.load() == 0, juce::String (watchers.load()));

    // many instances coming and going
    for (int round = 0; round < 3; ++round)
    {
        std::vector<std::unique_ptr<Proc>> many;
        for (int i = 0; i < 12; ++i) many.push_back (make (nullptr));
        while (! many.empty()) many.erase (many.begin() + (long) (many.size() / 2));
    }
    check ("36 pistes creees puis supprimees : registre propre", kick->hub->all().size() == 1);

    std::cout << (fails == 0 ? "Pistes : tout est bon" : "Pistes : " + juce::String (fails) + " echec(s)") << std::endl;
    return fails == 0 ? 0 : 1;
}
} // namespace tracks
