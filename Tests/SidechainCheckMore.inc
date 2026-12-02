    // (included by SidechainCheck.h, inside run())
    {
        Session s;
        s.band (1000.0f);
        s.play (0.6);
        s.clickDynamic();
        s.play (4.0); s.play (2.0);
        check ("Un seul clic sur Dynamique suffit quand le sidechain joue deja", s.proc.bp[0].src->load() > 0.5f && s.deepest < -5.0f && s.shallowest > -0.5f, s.result());
        s.proc.undo();
        check ("... et un seul Ctrl+Z annule tout", s.proc.bp[0].dynOn->load() < 0.5f && std::abs (s.proc.bp[0].dyn->load()) < 0.05f && s.proc.bp[0].src->load() < 0.5f
               && std::abs (s.proc.bp[0].thr->load() + 30.0f) < 0.1f, juce::String (s.proc.bp[0].thr->load(), 1));
    }
    {
        Session s;
        s.kickLevel = 0.03f;      // quiet kick track (-30 dB)
        s.band (1000.0f);
        s.play (0.6); s.clickDynamic(); s.play (4.0); s.play (2.0);
        check ("Kick tres faible (-30 dB) : le seuil s'adapte", s.deepest < -5.0f && s.shallowest > -0.5f, s.result() + ", seuil " + juce::String (s.proc.bp[0].thr->load(), 1));
        s.ed->setSize (1240, 700);
        if (pictures != juce::File())
        {
            for (int i = 0; i < 40 && s.proc.dynGainDb[0].load() > -5.0f; ++i) s.play (0.011);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (40);
            juce::Image img (juce::Image::ARGB, 1240, 700, true, juce::SoftwareImageType());
            { juce::Graphics g (img); s.ed->paintEntireComponent (g, true); }
            auto f = pictures.getChildFile ("12-sidechain.png"); f.deleteFile();
            juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (img, out);
        }
    }
    {
        Session s;
        s.kickOn = false;         // clicked while the transport is stopped, music starts later
        s.band (1000.0f);
        s.clickDynamic(); s.chooseSource (2);
        s.play (3.5);
        check ("Sidechain muet : le plugin le dit", showsText (*s.ed, juce::String::fromUTF8 ("Sidechain muet")) && s.deepest == 0.0f);
        if (pictures != juce::File())
        {
            juce::Image img (juce::Image::ARGB, s.ed->getWidth(), s.ed->getHeight(), true, juce::SoftwareImageType());
            { juce::Graphics g (img); s.ed->paintEntireComponent (g, true); }
            auto f = pictures.getChildFile ("13-sidechain-muet.png"); f.deleteFile();
            juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (img, out);
        }
        s.kickOn = true;
        s.play (4.0); s.play (2.0);
        check ("... puis la lecture demarre : tout se regle", s.deepest < -5.0f && s.shallowest > -0.5f, s.result());
    }
    {
        Session s (false);
        s.band (1000.0f); s.clickDynamic(); s.chooseSource (2); s.play (1.0);
        check ("Aucun sidechain branche : le plugin le dit", showsText (*s.ed, juce::String::fromUTF8 ("Sidechain non branché")));
    }
    {
        // somebody who sets the threshold by hand keeps it
        Session s;
        s.band (1000.0f); s.play (0.6); s.clickDynamic(); s.play (0.5);
        auto* t = s.proc.apvts.getParameter (PrismEQProcessor::pid (0, "thr"));
        t->setValueNotifyingHost (t->convertTo0to1 (-12.0f));
        s.play (4.0);
        check ("Seuil regle a la main pendant le calage : respecte", std::abs (s.proc.bp[0].thr->load() + 12.0f) < 0.1f, juce::String (s.proc.bp[0].thr->load(), 1));
        s.play (0.1);
        t->setValueNotifyingHost (t->convertTo0to1 (0.0f));
        s.play (4.0);
        check ("Seuil trop haut : le plugin le dit", showsText (*s.ed, juce::String::fromUTF8 ("Sous le seuil")), s.result());
        findButton<juce::TextButton> (*s.ed, "Caler")->triggerClick();
        s.play (4.0); s.play (2.0);
        check ("Bouton Caler : le seuil revient au bon endroit", s.deepest < -5.0f && s.shallowest > -0.5f, s.result());
    }
    {
        // a band set up before (project, preset) is not changed by switching Dynamic off and on
        Session s;
        s.band (1000.0f);
        auto set = [&] (const char* n, float v) { auto* p = s.proc.apvts.getParameter (PrismEQProcessor::pid (0, n)); p->setValueNotifyingHost (p->convertTo0to1 (v)); };
        set ("dyn", -9.0f); set ("thr", -22.0f);
        s.play (0.6); s.clickDynamic(); s.play (4.0);
        check ("Bande deja reglee : rien n'est modifie", std::abs (s.proc.bp[0].thr->load() + 22.0f) < 0.1f && std::abs (s.proc.bp[0].dyn->load() + 9.0f) < 0.05f
               && s.proc.bp[0].src->load() < 0.5f && s.proc.bp[0].scAuto->load() > 0.5f);
    }
