#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Small square button drawing a vector icon (fonts often lack arrow glyphs).
class IconButton : public juce::Button
{
public:
    enum class Icon { Undo, Redo };

    IconButton (Icon i) : juce::Button ({}), icon (i) {}

    void paintButton (juce::Graphics& g, bool over, bool down) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (findColour (juce::TextButton::buttonColourId).brighter (down ? 0.25f : over ? 0.12f : 0.0f));
        g.fillRoundedRectangle (r, 4.0f);

        const auto c = r.getCentre();
        const float s = juce::jmin (r.getWidth(), r.getHeight()) * 0.28f;
        juce::Path arc;
        // 3/4 circle arc with an arrow head at its start
        arc.addCentredArc (c.x, c.y + s * 0.15f, s, s, 0.0f, -juce::MathConstants<float>::pi * 0.75f, juce::MathConstants<float>::pi * 0.75f, true);
        juce::Path head;
        const auto start = arc.getPointAlongPath (0.0f);
        head.addTriangle (start.x - s * 0.55f, start.y - s * 0.1f, start.x + s * 0.35f, start.y - s * 0.55f, start.x + s * 0.2f, start.y + s * 0.45f);

        juce::AffineTransform flip;
        if (icon == Icon::Redo) flip = juce::AffineTransform::scale (-1.0f, 1.0f, c.x, c.y);

        g.setColour (findColour (juce::TextButton::textColourOffId).withAlpha (isEnabled() ? 1.0f : 0.3f));
        g.strokePath (arc, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), flip);
        g.fillPath (head, flip);
    }

private:
    Icon icon;
};
