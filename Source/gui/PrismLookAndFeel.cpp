#include "PrismLookAndFeel.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

PrismLookAndFeel::PrismLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, kBg);
    setColour (Slider::textBoxTextColourId, Colours::white.withAlpha (0.92f));
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::rotarySliderFillColourId, kAccent);
    setColour (ComboBox::backgroundColourId, kControl);
    setColour (ComboBox::outlineColourId, Colours::transparentBlack);
    setColour (ComboBox::textColourId, kText.brighter (0.3f));
    setColour (ComboBox::arrowColourId, kText);
    setColour (PopupMenu::backgroundColourId, Colour (0xff242332));
    setColour (PopupMenu::highlightedBackgroundColourId, kControlHot.brighter (0.15f));
    setColour (PopupMenu::textColourId, kText.brighter (0.3f));
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (PopupMenu::headerTextColourId, Colours::white);
    setColour (Label::textColourId, kText);
    setColour (TextButton::buttonColourId, kControl);
    setColour (TextButton::buttonOnColourId, kAccent);
    setColour (TextButton::textColourOffId, kText.brighter (0.3f));
    setColour (TextButton::textColourOnId, kInk);
    setColour (ToggleButton::textColourId, kText.brighter (0.2f));
    setColour (ToggleButton::tickColourId, kAccent);
    setColour (ToggleButton::tickDisabledColourId, kGridStrong);
    setColour (ScrollBar::thumbColourId, kControlHot.brighter (0.25f));
    setColour (TooltipWindow::backgroundColourId, Colour (0xff2b2a3b));
    setColour (TooltipWindow::textColourId, Colours::white.withAlpha (0.92f));
    setColour (TooltipWindow::outlineColourId, kGridStrong);
}

void PrismLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float a0, float a1, Slider& s)
{
    auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const float arcR = radius - 4.0f;
    const bool enabled = s.isEnabled();
    const bool hot = enabled && s.isMouseOverOrDragging (true);
    const Colour fill = s.findColour (Slider::rotarySliderFillColourId);

    Path bg;
    bg.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (kControl.withMultipliedAlpha (enabled ? 1.0f : 0.5f));
    g.strokePath (bg, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));

    // body: a flat disc that lifts when the mouse is on it
    const float kr = jmax (4.0f, radius - 11.0f);
    g.setColour (hot ? kControlHot : kControl.withMultipliedBrightness (enabled ? 1.0f : 0.8f));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);

    if (! enabled) return;

    // value arc: from 0 for +/- values, with a soft glow in the band's colour
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0) : a0;
    if (std::abs (ang - from) > 0.01f)
    {
        Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, jmin (from, ang), jmax (from, ang), true);
        g.setColour (fill.withAlpha (hot ? 0.30f : 0.16f));
        g.strokePath (val, PathStrokeType (10.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (fill);
        g.strokePath (val, PathStrokeType (5.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // live level (threshold knob): a thin white arc that moves with the sound
    if (const float level = (float) s.getProperties().getWithDefault ("level", -1.0); level > 0.0f)
    {
        Path lv;
        const float lr = radius - 8.6f;
        lv.addCentredArc (c.x, c.y, lr, lr, 0.0f, a0, a0 + jmin (1.0f, level) * (a1 - a0), true);
        g.setColour (Colours::white.withAlpha (a0 + level * (a1 - a0) > ang ? 1.0f : 0.5f));      // bright above the threshold
        g.strokePath (lv, PathStrokeType (2.4f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const Point<float> p1 = c.getPointOnCircumference (kr * 0.45f, ang), p2 = c.getPointOnCircumference (kr * 0.88f, ang);
    Path pointer;
    pointer.addLineSegment ({ p1, p2 }, 0.1f);
    g.setColour (Colours::white);
    g.strokePath (pointer, PathStrokeType (3.0f, PathStrokeType::curved, PathStrokeType::rounded));
}

// Bar sliders: the value written on a bar that fills up
void PrismLookAndFeel::drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                                         Slider::SliderStyle style, Slider& s)
{
    if (style != Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, style, s); return; }
    auto r = Rectangle<int> (x, y, w, h).toFloat().reduced (0.5f);
    const float alpha = s.isEnabled() ? 1.0f : 0.5f;
    g.setColour ((s.isEnabled() && s.isMouseOverOrDragging (true) ? kControlHot : kControl).withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (r, 6.0f);
    if (! s.isEnabled()) return;
    Graphics::ScopedSaveState clip (g);
    Path shape;
    shape.addRoundedRectangle (r, 6.0f);
    g.reduceClipRegion (shape);
    g.setColour (s.findColour (Slider::trackColourId).withAlpha (0.38f));
    g.fillRect (r.withRight (pos));
}

// Pill switch + text
void PrismLookAndFeel::drawToggleButton (Graphics& g, ToggleButton& b, bool over, bool)
{
    const bool on = b.getToggleState();
    const float alpha = b.isEnabled() ? 1.0f : 0.35f;
    const float h = 14.0f, w = 24.0f;
    Rectangle<float> pill (1.0f, ((float) b.getHeight() - h) * 0.5f, w, h);
    const Colour onCol = b.findColour (ToggleButton::tickColourId);

    g.setColour ((on ? onCol : (over ? kControlHot.brighter (0.15f) : kControlHot)).withMultipliedAlpha (alpha));
    g.fillRoundedRectangle (pill, h * 0.5f);
    const float d = h - 4.0f;
    g.setColour ((on ? kInk : kText).withMultipliedAlpha (alpha));
    g.fillEllipse (on ? pill.getRight() - d - 2.0f : pill.getX() + 2.0f, pill.getY() + 2.0f, d, d);

    g.setColour ((on ? Colours::white : b.findColour (ToggleButton::textColourId)).withMultipliedAlpha (alpha));
    g.setFont (Font (FontOptions (13.0f)));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft ((int) w + 6), Justification::centredLeft, 1);
}

void PrismLookAndFeel::drawButtonBackground (Graphics& g, Button& b, const Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    Colour c = b.getToggleState() ? b.findColour (TextButton::buttonOnColourId) : base;
    if (b.isEnabled()) c = down ? c.brighter (0.25f) : over ? c.brighter (0.12f) : c;
    else c = c.withMultipliedAlpha (0.5f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 6.0f);
}

Font PrismLookAndFeel::getTextButtonFont (TextButton&, int height) { return Font (FontOptions (jmin (13.0f, (float) height * 0.6f))); }

void PrismLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    auto r = Rectangle<int> (0, 0, w, h).toFloat().reduced (0.5f);
    const bool hot = box.isEnabled() && box.isMouseOver (true);
    g.setColour (hot ? kControlHot : box.findColour (ComboBox::backgroundColourId).withMultipliedAlpha (box.isEnabled() ? 1.0f : 0.5f));
    g.fillRoundedRectangle (r, 6.0f);

    const float ax = (float) w - 12.0f, ay = (float) h * 0.5f;
    Path p;
    p.startNewSubPath (ax - 3.5f, ay - 1.8f);
    p.lineTo (ax, ay + 1.8f);
    p.lineTo (ax + 3.5f, ay - 1.8f);
    g.setColour (box.findColour (ComboBox::arrowColourId).withAlpha (box.isEnabled() ? 0.9f : 0.3f));
    g.strokePath (p, PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

void PrismLookAndFeel::positionComboBoxText (ComboBox& box, Label& l)
{
    l.setBounds (3, 1, box.getWidth() - 22, box.getHeight() - 2);
    l.setFont (getComboBoxFont (box));
}

Font PrismLookAndFeel::getComboBoxFont (ComboBox& box) { return Font (FontOptions (jmin (13.0f, (float) box.getHeight() * 0.62f))); }
