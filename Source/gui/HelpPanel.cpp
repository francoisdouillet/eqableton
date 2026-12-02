#include "HelpPanel.h"
#include "ShapeSelector.h"
#include "Theme.h"
#include <BinaryData.h>

using namespace juce;
using namespace theme;

//==============================================================================
std::vector<HelpPanel::Chapter> HelpPanel::parse (const String& markdown)
{
    std::vector<Chapter> out;
    bool continues = false;                               // the previous line was a paragraph: same paragraph
    for (auto line : StringArray::fromLines (markdown))
    {
        line = line.trim();
        if (line.startsWith ("## ")) { out.push_back ({ line.substring (3), {} }); continues = false; continue; }
        if (line.isEmpty() || out.empty()) { continues = false; continue; }      // the document title is not shown
        auto& blocks = out.back().blocks;
        if (line.startsWith ("### "))     { blocks.push_back ({ Block::heading, line.substring (4), {} }); continues = false; }
        else if (line.startsWith ("- "))  { blocks.push_back ({ Block::bullet, line.substring (2), {} }); continues = false; }
        else if (line.startsWithChar ('|'))
        {
            const auto cells = StringArray::fromTokens (line.trimCharactersAtStart ("|").trimCharactersAtEnd ("|"), "|", "");
            continues = false;
            if (cells.size() < 2 || cells[0].containsOnly (" -:")) continue;     // separator line of a Markdown table
            blocks.push_back ({ Block::row, cells[0].trim(), cells[1].trim() });
        }
        else if (continues) blocks.back().text << " " << line;
        else { blocks.push_back ({ Block::paragraph, line, {} }); continues = true; }
    }
    return out;
}

String HelpPanel::fold (const String& s)
{
    static const String from = u8 ("àâäçéèêëîïôöùûüÀÂÄÇÉÈÊËÎÏÔÖÙÛÜ’"), to = "aaaceeeeiioouuuaaaceeeeiioouuu'";
    return s.replaceCharacters (from, to).toLowerCase();
}

//==============================================================================
struct HelpPanel::NavButton : public Button
{
    explicit NavButton (const String& t) : Button (t) { setMouseCursor (MouseCursor::PointingHandCursor); }
    void paintButton (Graphics& g, bool over, bool) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.0f, 1.0f);
        const bool on = getToggleState();
        if (on || over) { g.setColour (on ? kAccent : kControl); g.fillRoundedRectangle (r, 7.0f); }
        g.setColour (on ? kInk : over ? Colours::white : kText.brighter (0.2f));
        g.setFont (Font (FontOptions (14.0f, on ? Font::bold : Font::plain)));
        g.drawFittedText (getButtonText(), getLocalBounds().reduced (12, 0), Justification::centredLeft, 1);
    }
};

//==============================================================================
struct HelpPanel::Page : public Component
{
    struct Item { Rectangle<float> area; TextLayout layout, detail; int shape = -1; bool line = false; };
    std::vector<Item> items;

    static AttributedString styled (const String& markdown, float size, Colour colour, const String& words, bool allBold = false)
    {
        // **bold** parts, then the searched words on top
        struct Run { String text; bool bold; };
        std::vector<Run> runs;
        bool bold = false;
        for (auto rest = markdown; rest.isNotEmpty();)
        {
            const int i = rest.indexOf ("**");
            const auto part = i < 0 ? rest : rest.substring (0, i);
            if (part.isNotEmpty()) runs.push_back ({ part, bold || allBold });
            if (i < 0) break;
            rest = rest.substring (i + 2);
            bold = ! bold;
        }
        AttributedString a;
        a.setWordWrap (AttributedString::byWord);
        a.setLineSpacing (3.0f);
        for (const auto& r : runs)
        {
            const Font f (FontOptions (size, r.bold ? Font::bold : Font::plain));
            const Colour c = r.bold && ! allBold ? Colours::white : colour;
            const auto folded = fold (r.text);
            int pos = 0;
            while (pos < r.text.length())
            {
                const int hit = words.isEmpty() ? -1 : folded.indexOf (pos, words);
                if (hit < 0) { a.append (r.text.substring (pos), f, c); break; }
                if (hit > pos) a.append (r.text.substring (pos, hit), f, c);
                a.append (r.text.substring (hit, hit + words.length()), Font (FontOptions (size, Font::bold)), Colour (0xffffd23f));
                pos = hit + words.length();
            }
        }
        return a;
    }

    float add (float y, float x, float w, const AttributedString& s)
    {
        Item it;
        it.layout.createLayout (s, w);
        it.area = { x, y, w, it.layout.getHeight() };
        items.push_back (it);
        return y + it.area.getHeight();
    }

    void build (const std::vector<Chapter>& shown, const String& words, int width)
    {
        items.clear();
        const float left = 30.0f, w = jmin (760.0f, (float) width - 60.0f), keyW = jlimit (130.0f, 230.0f, w * 0.30f);
        const Colour body = kText.brighter (0.35f);
        float y = 24.0f;
        if (shown.empty())
            y = add (y, left, w, styled (u8 ("Rien trouvé. Essayez un autre mot, par exemple « kick », « pente » ou « latence »."), 15.0f, body, {}));

        for (const auto& ch : shown)
        {
            y = add (y, left, w, styled (ch.title, 25.0f, Colours::white, words, true)) + 12.0f;
            auto previous = Block::heading;
            for (const auto& b : ch.blocks)
            {
                switch (b.type)
                {
                    case Block::heading:
                        y = add (y + 16.0f, left, w, styled (b.text, 17.0f, Colours::white, words, true)) + 6.0f;
                        break;
                    case Block::paragraph:
                        y = add (y + (previous == Block::heading ? 0.0f : previous == Block::row ? 14.0f : 6.0f), left, w, styled (b.text, 15.0f, body, words)) + 6.0f;
                        break;
                    case Block::bullet:
                    {
                        const float top = y + (previous == Block::row ? 10.0f : 0.0f);
                        y = add (y + (previous == Block::row ? 12.0f : 2.0f), left + 18.0f, w - 18.0f, styled (b.text, 15.0f, body, words)) + 5.0f;
                        Item dot; dot.area = { left + 4.0f, top + 9.0f, 5.0f, 5.0f }; dot.shape = -2;
                        items.push_back (dot);
                        break;
                    }
                    case Block::row:
                    {
                        Item it;
                        const int type = params::typeNames().indexOf (b.text);
                        it.shape = type;
                        const float iconW = type >= 0 ? 44.0f : 0.0f;
                        it.layout.createLayout (styled (b.text, 15.0f, Colours::white, words, true), keyW - 12.0f);
                        it.detail.createLayout (styled (b.detail, 15.0f, body, words), w - keyW - iconW - 10.0f);
                        it.line = true;
                        it.area = { left, y, w, jmax (type >= 0 ? 26.0f : 0.0f, it.layout.getHeight(), it.detail.getHeight()) + 14.0f };
                        y = it.area.getBottom();
                        items.push_back (it);
                        break;
                    }
                }
                previous = b.type;
            }
            y += 30.0f;
        }
        keyWidth = keyW;
        setSize (width, (int) y + 20);
        repaint();
    }

    void paint (Graphics& g) override
    {
        const auto clip = g.getClipBounds().toFloat();
        for (const auto& it : items)
        {
            if (! it.area.intersects (clip)) continue;
            if (it.shape == -2) { g.setColour (kText); g.fillEllipse (it.area); continue; }
            if (! it.line) { it.layout.draw (g, it.area); continue; }

            auto r = it.area;
            g.setColour (kGridStrong.withAlpha (0.7f));
            g.drawHorizontalLine (roundToInt (r.getBottom()) - 1, r.getX(), r.getRight());
            r = r.reduced (0.0f, 7.0f);
            if (it.shape >= 0)
            {
                const auto icon = r.removeFromLeft (34.0f).withSizeKeepingCentre (34.0f, 26.0f);
                r.removeFromLeft (10.0f);
                g.setColour (kControl);
                g.fillRoundedRectangle (icon, 6.0f);
                g.setColour (Colours::white);
                g.strokePath (ShapeSelector::iconPath (it.shape, icon.reduced (6.0f, 5.0f)), PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
            }
            it.layout.draw (g, r.removeFromLeft (keyWidth));
            it.detail.draw (g, r);
        }
    }

    float keyWidth = 200.0f;
};

//==============================================================================
HelpPanel::HelpPanel()
{
    chapters = parse (String::fromUTF8 (BinaryData::modeemploi_md, BinaryData::modeemploi_mdSize));
    page = std::make_unique<Page>();

    for (int i = 0; i < (int) chapters.size(); ++i)
    {
        nav.push_back (std::make_unique<NavButton> (chapters[(size_t) i].title));
        nav.back()->onClick = [this, i] { showChapter (i); };
        addAndMakeVisible (*nav.back());
    }

    searchBox.setTextToShowWhenEmpty (u8 ("Chercher : kick, pente, latence…"), kText.withAlpha (0.7f));
    searchBox.setFont (Font (FontOptions (15.0f)));
    searchBox.setColour (TextEditor::backgroundColourId, kControl);
    searchBox.setColour (TextEditor::outlineColourId, Colours::transparentBlack);
    searchBox.setColour (TextEditor::focusedOutlineColourId, kText);
    searchBox.setColour (TextEditor::textColourId, Colours::white);
    searchBox.setIndents (10, 0);
    searchBox.setJustification (Justification::centredLeft);
    searchBox.onTextChange = [this] { search (searchBox.getText()); };
    searchBox.onEscapeKey = [this] { if (searchBox.isEmpty()) { if (onClose) onClose(); } else searchBox.clear(); };
    addAndMakeVisible (searchBox);

    closeBtn.setButtonText ("Fermer");
    closeBtn.onClick = [this] { if (onClose) onClose(); };
    addAndMakeVisible (closeBtn);

    view.setViewedComponent (page.get(), false);
    view.setScrollBarsShown (true, false);
    view.setScrollBarThickness (10);
    addAndMakeVisible (view);

    setOpaque (true);                 // nothing underneath is drawn while reading
    setWantsKeyboardFocus (true);
    showChapter (0);
}

HelpPanel::~HelpPanel() = default;

void HelpPanel::open()
{
    setVisible (true);
    toFront (false);
    if (isShowing()) grabKeyboardFocus();
}

void HelpPanel::showChapter (int index)
{
    current = jlimit (0, jmax (0, (int) chapters.size() - 1), index);
    query = {};
    if (searchBox.getText().isNotEmpty()) searchBox.setText ({}, false);
    refresh();
}

void HelpPanel::search (const String& words)
{
    query = fold (words.trim());
    refresh();
}

void HelpPanel::refresh()
{
    const int width = jmax (300, view.getMaximumVisibleWidth());
    std::vector<Chapter> shown;
    results = 0;
    if (query.length() < 2)
    {
        if (! chapters.empty()) shown.push_back (chapters[(size_t) current]);
    }
    else
    {
        // whole sections (heading + what follows) that contain the words, so that answers stay readable
        for (const auto& c : chapters)
        {
            Chapter found { c.title, {} };
            for (size_t i = 0; i < c.blocks.size();)
            {
                size_t end = i + 1;
                while (end < c.blocks.size() && c.blocks[end].type != Block::heading) ++end;
                bool match = false;
                for (size_t k = i; k < end; ++k)
                    match = match || fold (c.blocks[k].text.replace ("**", "")).contains (query) || fold (c.blocks[k].detail.replace ("**", "")).contains (query);
                if (match)
                {
                    ++results;
                    found.blocks.insert (found.blocks.end(), c.blocks.begin() + (std::ptrdiff_t) i, c.blocks.begin() + (std::ptrdiff_t) end);
                }
                i = end;
            }
            if (found.blocks.empty() && fold (c.title).contains (query)) { found = c; ++results; }
            if (! found.blocks.empty()) shown.push_back (found);
        }
    }
    for (int i = 0; i < (int) nav.size(); ++i) nav[(size_t) i]->setToggleState (query.length() < 2 && i == current, dontSendNotification);
    page->build (shown, query.length() < 2 ? String() : query, width);
    view.setViewPosition (0, 0);
}

bool HelpPanel::keyPressed (const KeyPress& k)
{
    if (k == KeyPress::escapeKey || k == KeyPress::F1Key) { if (onClose) onClose(); return true; }
    if (k == KeyPress::downKey || k == KeyPress::upKey) { view.setViewPosition (0, view.getViewPositionY() + (k == KeyPress::downKey ? 60 : -60)); return true; }
    return false;
}

void HelpPanel::resized()
{
    auto r = getLocalBounds();
    auto top = r.removeFromTop (kHeader).reduced (14, 11);
    closeBtn.setBounds (top.removeFromRight (80));
    top.removeFromRight (10);
    searchBox.setBounds (top.removeFromRight (jmin (340, top.getWidth() / 2)));

    auto left = r.removeFromLeft (kNav).reduced (12, 10);
    const int h = jlimit (22, 34, nav.empty() ? 30 : left.getHeight() / (int) nav.size());
    for (auto& b : nav) b->setBounds (left.removeFromTop (h));

    view.setBounds (r.withTrimmedRight (4).withTrimmedBottom (4));
    const int y = view.getViewPositionY();
    refresh();
    view.setViewPosition (0, y);
}

void HelpPanel::paint (Graphics& g)
{
    g.fillAll (kPanel);
    g.setColour (kBg);
    g.fillRect (getLocalBounds().removeFromTop (kHeader));
    g.setColour (Colours::white);
    g.setFont (Font (FontOptions (19.0f, Font::bold)));
    g.drawText ("Mode d'emploi", Rectangle<int> (24, 0, 300, kHeader), Justification::centredLeft);
    g.setColour (kBg.withAlpha (0.45f));
    g.fillRect (0, kHeader, kNav, getHeight() - kHeader);
}
