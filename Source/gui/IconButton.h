#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

// Small square button drawing a vector icon (fonts often lack arrow glyphs).
class IconButton : public juce::Button
{
public:
    enum class Icon { Undo, Redo };

    IconButton (Icon i) : juce::Button ({}), icon (i) {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (isEnabled() ? (down ? theme::kControlHot.brighter (0.2f) : over ? theme::kControlHot : theme::kControl)
                                 : theme::kControl.withMultipliedAlpha (0.5f));
        g.fillRoundedRectangle (r, 6.0f);

        // U-turn arrow pointing left (mirrored for redo)
        const auto c = r.getCentre();
        const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.27f;
        juce::Path p;
        p.startNewSubPath (c.x - s, c.y - s * 0.45f);
        p.lineTo (c.x + s * 0.25f, c.y - s * 0.45f);
        p.cubicTo (c.x + s * 1.25f, c.y - s * 0.45f, c.x + s * 1.25f, c.y + s * 0.9f, c.x + s * 0.25f, c.y + s * 0.9f);
        p.lineTo (c.x - s * 0.5f, c.y + s * 0.9f);
        p.startNewSubPath (c.x - s * 0.4f, c.y - s * 1.05f);
        p.lineTo (c.x - s, c.y - s * 0.45f);
        p.lineTo (c.x - s * 0.4f, c.y + s * 0.15f);

        juce::AffineTransform flip;
        if (icon == Icon::Redo) flip = juce::AffineTransform::scale (-1.0f, 1.0f, c.x, c.y);
        g.setColour (findColour (juce::TextButton::textColourOffId).withAlpha (isEnabled() ? 1.0f : 0.3f));
        g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), flip);
    }

private:
    Icon icon;
};
