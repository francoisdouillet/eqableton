// Makes dynamic bands work from the first click, and says why when one does nothing.
// (part of PrismEQProcessor, message thread only)
#include "PluginProcessor.h"

using namespace juce;

void PrismEQProcessor::setPlain (int band, const char* name, float value)
{
    if (auto* p = apvts.getParameter (pid (band, name)))
    {
        const float n = p->convertTo0to1 (value);
        if (p->getValue() == n) return;
        p->beginChangeGesture();
        p->setValueNotifyingHost (n);
        p->endChangeGesture();
    }
}

// "Listens to everything": a very wide band-pass (-1 dB at 50 Hz, -3 dB at 3 kHz). A kick must trigger
// a band wherever the band is; "Auto" would only listen around the band's own frequency.
bool PrismEQProcessor::listensToEverything (int b) const
{
    const auto& p = bp[(size_t) b];
    return p.scAuto->load() < 0.5f && std::abs (p.scFreq->load() - 300.0f) < 1.0f && p.scQ->load() < 0.101f;
}

void PrismEQProcessor::updateDetectorZone (int b)
{
    const auto& p = bp[(size_t) b];
    // in Spectral mode the detector zone is also the zone that is processed: it stays on the band
    const bool wide = p.src->load() > 0.5f && (int) p.det->load() != 2;
    if (wide && p.scAuto->load() > 0.5f)
    {
        setPlain (b, "scauto", 0.0f); setPlain (b, "scfreq", 300.0f); setPlain (b, "scq", 0.1f);
    }
    else if (! wide && listensToEverything (b)) setPlain (b, "scauto", 1.0f);
}

void PrismEQProcessor::dynamicTurnedOn (int b)
{
    if (b < 0 || std::abs (bp[(size_t) b].dyn->load()) > 0.05f) return;   // already set up: leave it alone
    setPlain (b, "dyn", -6.0f);
    if (sidechainHeard()) setPlain (b, "src", 1.0f);                      // a track is routed there: that is what it is for
    updateDetectorZone (b);
    fitThreshold (b);
}

void PrismEQProcessor::chooseSource (int b, bool sidechain)
{
    if (b < 0) return;
    setPlain (b, "src", sidechain ? 1.0f : 0.0f);
    if (std::abs (bp[(size_t) b].dyn->load()) < 0.05f) setPlain (b, "dyn", -6.0f);
    updateDetectorZone (b);
    fitThreshold (b);
}

void PrismEQProcessor::chooseDetection (int b, int detection)
{
    if (b < 0) return;
    setPlain (b, "det", (float) detection);
    updateDetectorZone (b);
}

void PrismEQProcessor::fitThreshold (int b)
{
    if (b < 0) return;
    auto& f = fits[(size_t) b];
    f.ticksLeft = 60 * 20;                    // gives up after a minute without sound
    f.listening = 0;
    f.peakDb = -200.0f;
    f.thresholdAtStart = bp[(size_t) b].thr->load();
    detFitDb[(size_t) b].store (-200.0f);
}

void PrismEQProcessor::updateDynamicHelper()
{
    if (scPeak.exchange (0.0f) > 3.0e-4f) scHeardAt = ticks;

    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& p = bp[(size_t) b];
        const float level = detFitDb[(size_t) b].exchange (-200.0f);
        if (level > -75.0f) detHeardAt[(size_t) b] = ticks;
        if (level > p.thr->load()) overAt[(size_t) b] = ticks;

        auto& f = fits[(size_t) b];
        if (f.ticksLeft <= 0) continue;
        --f.ticksLeft;
        // the user took over, or the band is gone
        if (p.used->load() < 0.5f || p.dynOn->load() < 0.5f || std::abs (p.thr->load() - f.thresholdAtStart) > 0.01f) { f.ticksLeft = 0; continue; }
        if (level > -75.0f) f.peakDb = jmax (f.peakDb, level);
        if (f.peakDb <= -75.0f) continue;     // still silent
        if (++f.listening < 50) continue;     // 2.5 s: several kicks

        // the loudest moments reach the whole range, with a little margin
        const float target = jlimit (-80.0f, 0.0f, f.peakDb - std::abs (p.dyn->load()) - 1.5f);
        f.ticksLeft = 0;
        const ScopedValueSetter<bool> guard (applyingSnapshot, true);      // part of the click that started it: no undo step of its own
        setPlain (b, "thr", target);
        overAt[(size_t) b] = ticks;
    }
}

PrismEQProcessor::DynamicState PrismEQProcessor::dynamicState (int b) const
{
    if (b < 0) return DynamicState::off;
    const auto& p = bp[(size_t) b];
    if (p.used->load() < 0.5f || p.on->load() < 0.5f || p.dynOn->load() < 0.5f || ! eq::hasGain ((int) p.type->load())) return DynamicState::off;
    if (std::abs (p.dyn->load()) < 0.05f) return DynamicState::noRange;
    if (p.src->load() > 0.5f)
    {
        if (! sidechainConnected.load()) return DynamicState::noSidechain;
        if (! sidechainHeard()) return DynamicState::silentSidechain;
    }
    if (fits[(size_t) b].ticksLeft > 0) return DynamicState::fitting;
    if (ticks - detHeardAt[(size_t) b] < 60 && ticks - overAt[(size_t) b] > 60) return DynamicState::belowThreshold;
    return DynamicState::ok;
}
