#include "InstancePanel.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

struct InstancePanel::RowComponent : public Component, public SettableTooltipClient
{
    explicit RowComponent (InstancePanel& o) : owner (o)
    {
        name.setFont (Font (FontOptions (13.5f, Font::bold)));
        name.setColour (Label::textColourId, Colours::white);
        name.setColour (Label::backgroundWhenEditingColourId, kPlot);
        name.setColour (TextEditor::highlightColourId, kControlHot);
        name.setInterceptsMouseClicks (false, true);          // the row handles clicks; the editor gets its own
        name.setBorderSize ({ 0, 2, 0, 2 });
        name.setMinimumHorizontalScale (0.8f);
        name.onTextChange = [this] { if (owner.onRename) owner.onRename (row.id, name.getText().trim()); };
        addAndMakeVisible (name);

        openBtn.setButtonText (u8 ("Régler"));
        openBtn.onClick = [this] { if (owner.onOpen) owner.onOpen (row.id); };
        addChildComponent (openBtn);

        onBtn.setTooltip (u8 ("Activer ou couper ce PrismEQ (bypass)"));
        onBtn.onClick = [this] { if (owner.onBypass) owner.onBypass (row.id, ! onBtn.getToggleState()); };
        addAndMakeVisible (onBtn);
        setRepaintsOnMouseActivity (true);
    }

    void set (const Row& r)
    {
        row = r;
        if (! name.isBeingEdited() && name.getText() != r.name) name.setText (r.name, dontSendNotification);
        openBtn.setVisible (! r.self);
        openBtn.setEnabled (! r.windowOpen);
        openBtn.setTooltip (r.windowOpen ? u8 ("Sa propre fenêtre est ouverte : réglez-le là-bas, ou fermez-la d'abord")
                                         : u8 ("Régler ce PrismEQ depuis cette fenêtre"));
        onBtn.setToggleState (! r.bypassed, dontSendNotification);
        setTooltip (r.self ? u8 ("Ce PrismEQ. Double-clic sur le nom : renommer")
                           : u8 ("Clic : comparer avec cette piste seulement. Double-clic sur le nom : renommer"));
        repaint();
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (! row.self && e.getNumberOfClicks() == 1 && ! e.mouseWasDraggedSinceMouseDown() && owner.onFocus) owner.onFocus (row.id);
    }
    void mouseDoubleClick (const MouseEvent&) override { name.showEditor(); }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        curveArea = r.removeFromLeft (78);
        r.removeFromLeft (8);
        auto right = r.removeFromRight (92);
        onBtn.setBounds (right.removeFromRight (28).withSizeKeepingCentre (28, 22));
        openBtn.setBounds (right.withTrimmedRight (6).withSizeKeepingCentre (right.getWidth() - 6, 24));
        name.setBounds (r.removeFromTop (19));
        statusArea = r.withTrimmedLeft (2);
    }

    void paint (Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (2.0f);
        g.setColour (row.focused ? kControlHot : isMouseOver (true) ? kControl.withAlpha (0.75f) : kControl.withAlpha (0.4f));
        g.fillRoundedRectangle (r, 7.0f);
        if (row.focused) { g.setColour (Colours::white); g.drawRoundedRectangle (r, 7.0f, 1.3f); }

        // its EQ curve, in the colours of the frequencies
        auto c = curveArea.toFloat();
        g.setColour (kPlot);
        g.fillRoundedRectangle (c, 4.0f);
        Path p;
        for (int i = 0; i < kCurvePoints; ++i)
        {
            const float x = c.getX() + c.getWidth() * (float) i / (float) (kCurvePoints - 1);
            const float y = jlimit (c.getY() + 2.0f, c.getBottom() - 2.0f, c.getCentreY() - row.curveDb[(size_t) i] / 15.0f * c.getHeight() * 0.5f);
            i == 0 ? p.startNewSubPath (x, y) : p.lineTo (x, y);
        }
        ColourGradient cg (freqColour (20.0), c.getX(), 0.0f, freqColour (20000.0), c.getRight(), 0.0f, false);
        for (int i = 1; i < 6; ++i) cg.addColour (i / 6.0, freqColour (20.0 * std::pow (1000.0, i / 6.0)));
        g.setGradientFill (cg);
        if (row.bypassed) g.setOpacity (0.3f);
        g.strokePath (p, PathStrokeType (1.8f));

        // what it does to this track
        g.setFont (Font (FontOptions (11.5f)));
        String s;
        g.setColour (kText);
        if (row.self)               s = u8 ("cette piste");
        else if (row.silent)        s = u8 ("silencieuse");
        else if (row.collision < 0.3f) s = u8 ("ne gêne pas");
        else
        {
            const bool strong = row.collision > 0.65f;
            s = (strong ? u8 ("gêne vers ") : u8 ("gêne un peu vers ")) + fmtFreq (row.collisionFreq);
            g.setColour (freqColour (row.collisionFreq).withAlpha (strong ? 1.0f : 0.8f));
        }
        g.drawFittedText (s, statusArea, Justification::centredLeft, 1);
    }

    InstancePanel& owner;
    Row row;
    Label name;
    TextButton openBtn;
    ToggleButton onBtn;
    Rectangle<int> curveArea, statusArea;
};

InstancePanel::InstancePanel()
{
    closeBtn.setButtonText (u8 ("×"));
    closeBtn.setTooltip (u8 ("Cacher la liste (les collisions restent affichées ; le bouton Pistes les arrête)"));
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeBtn);
    view.setViewedComponent (&list, false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (8);
    addAndMakeVisible (view);
}

InstancePanel::~InstancePanel() = default;

int InstancePanel::idealHeight() const { return kHeader + kFooter + kRow * jlimit (1, 6, (int) data.size()) + 4; }

void InstancePanel::setRows (const std::vector<Row>& r)
{
    if (r == data) return;
    const bool countChanged = r.size() != data.size();
    data = r;
    if (countChanged)
    {
        while (rows.size() > data.size()) rows.pop_back();
        while (rows.size() < data.size())
        {
            rows.push_back (std::make_unique<RowComponent> (*this));
            list.addAndMakeVisible (*rows.back());
        }
    }
    for (size_t i = 0; i < data.size(); ++i) rows[i]->set (data[i]);
    if (countChanged) { resized(); repaint(); }
}

void InstancePanel::resized()
{
    auto r = getLocalBounds().reduced (6, 0);
    closeBtn.setBounds (r.removeFromTop (kHeader).removeFromRight (24).withSizeKeepingCentre (24, 22));
    r.removeFromBottom (kFooter);
    view.setBounds (r);
    const int h = kRow * (int) rows.size();
    const int w = r.getWidth() - (h > r.getHeight() ? 10 : 0);
    list.setSize (w, h);
    for (size_t i = 0; i < rows.size(); ++i) rows[i]->setBounds (0, kRow * (int) i, w, kRow);
}

void InstancePanel::paint (Graphics& g)
{
    g.setColour (kPanel.withAlpha (0.97f));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);
    g.setColour (Colours::white);
    g.setFont (Font (FontOptions (14.5f, Font::bold)));
    g.drawText ("Pistes", getLocalBounds().removeFromTop (kHeader).withTrimmedLeft (14), Justification::centredLeft);
    g.setColour (kText.withAlpha (0.85f));
    g.setFont (Font (FontOptions (11.5f)));
    g.drawFittedText (data.size() <= 1 ? u8 ("Ajoutez PrismEQ sur d'autres pistes : elles apparaîtront ici.")
                                       : u8 ("Marqueurs blancs sur le graphique : fréquences que deux pistes se disputent. Tirez-en un pour créer une bande."),
                      getLocalBounds().removeFromBottom (kFooter).reduced (14, 4), Justification::centredLeft, 2);
}
