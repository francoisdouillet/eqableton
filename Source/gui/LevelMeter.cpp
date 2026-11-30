#include "LevelMeter.h"
#include "Theme.h"

using namespace juce;
using namespace theme;

LevelMeter::LevelMeter (PrismEQProcessor& p) : proc (p)
{
    setTooltip (u8 ("Niveau de sortie (crête). Cliquez sur la valeur pour la remettre à zéro."));
    startTimerHz (30);
}

void LevelMeter::timerCallback()
{
    for (size_t ch = 0; ch < 2; ++ch)
    {
        const float pk = proc.outPeak[ch].exchange (0.0f);
        const float db = Decibels::gainToDecibels (pk, -100.0f);
        // instant attack, ~20 dB/s fall
        levelDb[ch] = db > levelDb[ch] ? db : jmax (-100.0f, levelDb[ch] - 0.7f);
        holdDb = jmax (holdDb, db);
    }
    repaint();
}

void LevelMeter::mouseDown (const MouseEvent&)
{
    holdDb = -100.0f;
    repaint();
}

float LevelMeter::dbToY (float db, Rectangle<float> a) const
{
    return jmap (jlimit (kMinDb, kMaxDb, db), kMinDb, kMaxDb, a.getBottom(), a.getY());
}

void LevelMeter::paint (Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto top = r.removeFromTop (18.0f);

    // peak-hold readout (red above 0 dBFS)
    g.setFont (Font (FontOptions (11.0f, Font::bold)));
    g.setColour (holdDb > 0.0f ? Colour (0xffff5a4f) : kText);
    g.drawText (holdDb <= -99.0f ? String ("-inf") : String (holdDb, 1), top, Justification::centred);

    auto bars = r.withTrimmedBottom (18.0f).reduced (4.0f, 2.0f);
    g.setColour (kPlot);
    g.fillRoundedRectangle (bars, 3.0f);

    const float w = (bars.getWidth() - 2.0f) * 0.5f;
    for (int ch = 0; ch < 2; ++ch)
    {
        auto bar = Rectangle<float> (bars.getX() + (float) ch * (w + 2.0f), bars.getY(), w, bars.getHeight());
        const float y = dbToY (levelDb[(size_t) ch], bar);
        const float y0 = dbToY (0.0f, bar), y6 = dbToY (-6.0f, bar);
        // green up to -6 dB, amber up to 0 dB, red above
        g.setColour (Colour (0xff4ccf7a));
        g.fillRect (Rectangle<float>::leftTopRightBottom (bar.getX(), jmax (y, y6), bar.getRight(), bar.getBottom()));
        if (y < y6)
        {
            g.setColour (Colour (0xffe0b341));
            g.fillRect (Rectangle<float>::leftTopRightBottom (bar.getX(), jmax (y, y0), bar.getRight(), y6));
        }
        if (y < y0)
        {
            g.setColour (Colour (0xffff5a4f));
            g.fillRect (Rectangle<float>::leftTopRightBottom (bar.getX(), y, bar.getRight(), y0));
        }
    }

    // 0 dB tick
    g.setColour (Colours::white.withAlpha (0.5f));
    const float y0 = dbToY (0.0f, bars);
    g.drawHorizontalLine (roundToInt (y0), bars.getX(), bars.getRight());

    g.setFont (Font (FontOptions (10.0f)));
    g.setColour (kText.withAlpha (0.7f));
    g.drawText ("L  R", r.removeFromBottom (16.0f), Justification::centred);
}
