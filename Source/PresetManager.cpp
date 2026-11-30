#include "PresetManager.h"
#include "dsp/FilterDesign.h"

namespace factory
{
// Slope indices: 0 = 6, 1 = 12, 2 = 18, 3 = 24 dB/oct
const std::vector<Preset>& presets()
{
    using namespace eq;
    static const std::vector<Preset> list
    {
        { "Initialiser", {} },
        { "Voix", {
            { LowCut,    90.0f,  0.0f, 0.71f, 2 },
            { Bell,     300.0f, -2.5f, 1.2f },
            { Bell,    3200.0f,  2.0f, 0.9f },
            { Bell,    6500.0f,  0.0f, 3.0f, 1, true, -6.0f, -28.0f, 1.0f, 60.0f },   // dynamic de-essing
            { HighShelf, 12000.0f, 2.0f, 0.71f } } },
        { "Basse", {
            { LowCut,    30.0f,  0.0f, 0.71f, 3 },
            { Bell,      80.0f,  2.0f, 0.9f },
            { Bell,     250.0f, -3.0f, 1.4f },
            { Bell,     800.0f,  1.5f, 1.2f },
            { HighCut,  6000.0f, 0.0f, 0.71f, 1 } } },
        { "Kick", {
            { LowCut,    25.0f,  0.0f, 0.71f, 3 },
            { Bell,      60.0f,  3.0f, 1.2f },
            { Bell,     350.0f, -4.0f, 1.8f },
            { Bell,    4000.0f,  3.0f, 1.5f } } },
        { "Synthé", {
            { LowCut,   120.0f,  0.0f, 0.71f, 1 },
            { Bell,     500.0f, -2.0f, 1.0f },
            { Bell,    2500.0f,  0.0f, 1.2f, 1, true, -4.0f, -24.0f, 10.0f, 120.0f },  // tames harsh peaks
            { HighShelf, 8000.0f, 2.5f, 0.71f } } },
        { "Bus", {
            { LowCut,    25.0f,  0.0f, 0.71f, 1 },
            { LowShelf,  100.0f, 1.0f, 0.71f },
            { Bell,     400.0f, -1.0f, 0.8f },
            { HighShelf, 10000.0f, 1.5f, 0.71f } } },
        { "Mastering", {
            { LowCut,    20.0f,  0.0f, 0.71f, 3 },
            { TiltShelf, 1000.0f, 0.8f, 0.71f },
            { Bell,     250.0f, -0.7f, 0.8f },
            { HighShelf, 14000.0f, 1.0f, 0.71f } } },
    };
    return list;
}
} // namespace factory
