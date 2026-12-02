#pragma once

#include "../Parameters.h"
#include "../dsp/FilterDesign.h"
#include "Theme.h"

// Filter shapes as buttons: each one shows the real response of its type (drawn from the
// analog prototypes used by the engine), so the shape is picked by eye instead of by name.
class ShapeSelector : public juce::Component
{
public:
    ShapeSelector()
    {
        // most used shapes first
        static const int order[] = { eq::Bell, eq::LowShelf, eq::HighShelf, eq::LowCut, eq::HighCut,
                                     eq::Notch, eq::BandPass, eq::TiltShelf, eq::FlatTilt, eq::AllPass };
        for (int t : order)
        {
            auto b = std::make_unique<ShapeButton> (t);
            b->setTooltip (params::typeNames()[t]);
            b->onClick = [this, t] { if (attachment != nullptr) attachment->setValueAsCompleteGesture ((float) t); };
            addAndMakeVisible (*b);
            buttons.push_back (std::move (b));
        }
    }

    // parameter = the band's "type" (nullptr: no band)
    void attach (juce::RangedAudioParameter* p)
    {
        attachment.reset();
        setEnabled (p != nullptr);
        if (p == nullptr) { setCurrent (-1); return; }
        attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v) { setCurrent (juce::roundToInt (v)); });
        attachment->sendInitialUpdate();
    }

    void setAccent (juce::Colour c)
    {
        for (auto& b : buttons) if (b->colour != c) { b->colour = c; b->repaint(); }
    }

    // Drawing of a shape (its real response) inside r
    static juce::Path iconPath (int type, juce::Rectangle<float> r)
    {
        // response between 60 Hz and 16 kHz, +/- 14 dB, drawn inside the button
        juce::Path icon;
        constexpr int n = 40;
        for (int i = 0; i <= n; ++i)
        {
            const double f = 60.0 * std::pow (16000.0 / 60.0, i / (double) n);
            const bool cut = eq::isCut (type);
            double db = type == eq::AllPass
                          ? -9.0 * std::atan (2.2 * std::log (f / 1000.0)) / 1.4        // its phase, not its (flat) level
                          : eq::analogMagnitudeDb (type, type == eq::LowCut ? 300.0 : type == eq::HighCut ? 3200.0 : 1000.0,
                                                   eq::hasGain (type) ? (type == eq::Bell ? 12.0 : 10.0) : 0.0,
                                                   type == eq::Notch ? 1.0 : type == eq::BandPass ? 1.0 : type == eq::Bell ? 1.4 : 0.71,
                                                   eq::Slope (cut ? 24.0 : 12.0), f);
            if (type == eq::Bell) db -= 5.0;
            if (type == eq::LowShelf || type == eq::HighShelf) db -= 5.0;
            if (! eq::hasGain (type) && type != eq::AllPass) db += 8.0;
            const float x = r.getX() + r.getWidth() * (float) i / (float) n;
            const float y = juce::jmap ((float) juce::jlimit (-11.0, 11.0, db), -11.0f, 11.0f, r.getBottom(), r.getY());
            i == 0 ? icon.startNewSubPath (x, y) : icon.lineTo (x, y);
        }
        return icon;
    }

    std::function<void()> onTypeChanged;

    void resized() override
    {
        constexpr int cols = 5, gap = 3;
        const float w = (float) (getWidth() - gap * (cols - 1)) / (float) cols;
        const int h = (getHeight() - gap) / 2;
        for (int i = 0; i < (int) buttons.size(); ++i)
            buttons[(size_t) i]->setBounds (juce::roundToInt ((float) (i % cols) * (w + gap)), (i / cols) * (h + gap), (int) w, h);
    }

private:
    struct ShapeButton : juce::Button
    {
        explicit ShapeButton (int t) : juce::Button (params::typeNames()[t]), type (t) {}

        void resized() override
        {
            icon = iconPath (type, getLocalBounds().toFloat().reduced (6.0f, 5.0f));
        }

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const bool on = getToggleState();
            auto r = getLocalBounds().toFloat().reduced (0.5f);
            const float alpha = isEnabled() ? 1.0f : 0.35f;
            g.setColour ((on ? colour : over || down ? theme::kControlHot : theme::kControl).withMultipliedAlpha (alpha));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour ((on ? theme::kInk : over ? juce::Colours::white : theme::kText).withMultipliedAlpha (alpha));
            g.strokePath (icon, juce::PathStrokeType (on ? 2.2f : 1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const int type;
        juce::Colour colour { theme::kAccent };
        juce::Path icon;
    };

    void setCurrent (int t)
    {
        for (auto& b : buttons) b->setToggleState (b->type == t, juce::dontSendNotification);
        if (t >= 0 && onTypeChanged) onTypeChanged();
    }

    std::vector<std::unique_ptr<ShapeButton>> buttons;
    std::unique_ptr<juce::ParameterAttachment> attachment;
};
