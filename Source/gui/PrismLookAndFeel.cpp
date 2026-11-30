#include "PrismLookAndFeel.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

PrismLookAndFeel::PrismLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, kBg);
    setColour (Slider::textBoxTextColourId, kText);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::rotarySliderFillColourId, kAccent);
    setColour (ComboBox::backgroundColourId, Colour (0xff222630));
    setColour (ComboBox::outlineColourId, Colour (0xff333845));
    setColour (ComboBox::textColourId, kText);
    setColour (ComboBox::arrowColourId, kText);
    setColour (PopupMenu::backgroundColourId, Colour (0xff1d2028));
    setColour (PopupMenu::highlightedBackgroundColourId, kAccent.withAlpha (0.3f));
    setColour (PopupMenu::textColourId, kText);
    setColour (PopupMenu::highlightedTextColourId, Colours::white);
    setColour (Label::textColourId, kText);
    setColour (TextButton::buttonColourId, Colour (0xff2a2e38));
    setColour (TextButton::textColourOffId, kText);
    setColour (ToggleButton::textColourId, kText);
    setColour (ToggleButton::tickColourId, kAccent);
    setColour (ToggleButton::tickDisabledColourId, kGridStrong);
}

void PrismLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float a0, float a1, Slider& s)
{
    auto bounds = Rectangle<int> (x, y, w, h).toFloat().reduced (3.0f);
    const float radius = jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float ang = a0 + pos * (a1 - a0);
    const float arcR = radius - 3.0f;
    const bool enabled = s.isEnabled();

    Path bg;
    bg.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (Colour (0xff2a2e37));
    g.strokePath (bg, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));

    if (enabled)
    {
        const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
        const float from = bipolar ? a0 + (float) s.valueToProportionOfLength (0.0) * (a1 - a0) : a0;
        Path val;
        val.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, jmin (from, ang), jmax (from, ang), true);
        g.setColour (s.findColour (Slider::rotarySliderFillColourId));
        g.strokePath (val, PathStrokeType (4.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const float kr = radius - 9.0f;
    g.setColour (Colour (0xff20242c));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (Colour (0xff363b47));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.0f);

    g.setColour (enabled ? Colours::white.withAlpha (0.85f) : kGridStrong);
    const Point<float> p1 = c.getPointOnCircumference (kr * 0.35f, ang), p2 = c.getPointOnCircumference (kr * 0.9f, ang);
    g.drawLine ({ p1, p2 }, 2.0f);
}

