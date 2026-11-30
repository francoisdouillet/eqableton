#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

PrismEQProcessor::PrismEQProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)
                                       // optional external trigger for dynamic bands (off until the host routes a track to it)
                                       .withInput ("Sidechain", AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "PARAMS", params::createLayout())
{
    for (int b = 0; b < kNumBands; ++b)
    {
        bp[(size_t) b].attach (apvts, b);
        dynGainDb[(size_t) b].store (0.0f);
    }
    outGain      = apvts.getRawParameterValue ("output");
    inGain       = apvts.getRawParameterValue ("input");
    bypass       = apvts.getRawParameterValue ("bypass");
    gainScale    = apvts.getRawParameterValue ("scale");
    analyzerMode = apvts.getRawParameterValue ("analyzer");
    displayRange = apvts.getRawParameterValue ("range");
    bypassParam  = apvts.getParameter ("bypass");
}

bool PrismEQProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    if (out != layouts.getMainInputChannelSet())
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto sc = layouts.getChannelSet (true, 1);
        if (! sc.isDisabled() && sc != AudioChannelSet::mono() && sc != AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void PrismEQProcessor::prepareToPlay (double sampleRate, int)
{
    sr = sampleRate;
    currentSampleRate.store (sampleRate);
    for (auto& b : bands) b.prepare (sr);
    solo.prepare (sr);
    dry.setSize (2, kMaxChunk);
    outSmooth.reset (sampleRate, 0.05);
    outSmooth.setCurrentAndTargetValue (Decibels::decibelsToGain (outGain->load()));
    inSmooth.reset (sampleRate, 0.05);
    inSmooth.setCurrentAndTargetValue (Decibels::decibelsToGain (inGain->load()));
    bypassMix.reset (sampleRate, eq::EQBand::kFadeSeconds);
    bypassMix.setCurrentAndTargetValue (bypass->load() > 0.5f ? 1.0f : 0.0f);
}

void PrismEQProcessor::pushAnalyzer (AnalyzerFifo& f, const float* L, const float* R, int n)
{
    float tmp[512];
    for (int start = 0; start < n; start += 512)
    {
        const int len = jmin (512, n - start);
        for (int i = 0; i < len; ++i)
            tmp[i] = R != nullptr ? 0.5f * (L[start + i] + R[start + i]) : L[start + i];
        f.push (tmp, len);
    }
}

void PrismEQProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)          { process (buffer, false); }
void PrismEQProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)  { process (buffer, true); }

void PrismEQProcessor::process (AudioBuffer<float>& buffer, bool forceBypass)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int ch = getTotalNumInputChannels(); ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, n);

    // main bus channels only (the sidechain channels follow them in the buffer)
    const int nch = jmin (2, getMainBusNumOutputChannels(), buffer.getNumChannels());
    if (nch == 0 || n == 0) return;

    // External sidechain (only when the host has enabled the bus)
    float* scPtr[2] = { nullptr, nullptr };
    if (getBusCount (true) > 1 && getBus (true, 1)->isEnabled())
    {
        auto sc = getBusBuffer (buffer, true, 1);
        if (sc.getNumChannels() > 0)
        {
            scPtr[0] = sc.getWritePointer (0);
            scPtr[1] = sc.getNumChannels() > 1 ? sc.getWritePointer (1) : scPtr[0];
            for (int ch = 0; ch < jmin (2, sc.getNumChannels()); ++ch)   // same NaN protection as the main input
                for (int i = 0; i < n; ++i)
                    if (! std::isfinite (scPtr[ch][i])) scPtr[ch][i] = 0.0f;
        }
    }
    sidechainConnected.store (scPtr[0] != nullptr, std::memory_order_relaxed);

    // Split large host blocks so the preallocated dry buffer is always big enough
    for (int start = 0; start < n; start += kMaxChunk)
    {
        const int len = jmin (kMaxChunk, n - start);
        AudioBuffer<float> view (buffer.getArrayOfWritePointers(), nch, start, len);
        processChunk (view, scPtr[0] != nullptr ? scPtr[0] + start : nullptr,
                            scPtr[1] != nullptr ? scPtr[1] + start : nullptr, forceBypass);
    }
}

void PrismEQProcessor::processChunk (AudioBuffer<float>& buffer, const float* scL, const float* scR, bool forceBypass)
{
    const int n = buffer.getNumSamples();
    const int nch = buffer.getNumChannels();
    float* L = buffer.getWritePointer (0);
    float* R = nch > 1 ? buffer.getWritePointer (1) : nullptr;

    // A NaN/Inf from upstream would poison the filter states forever: replace it by silence.
    for (int ch = 0; ch < nch; ++ch)
    {
        float* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (d[i])) d[i] = 0.0f;
    }

    // Keep the untouched input for the bypass crossfade
    for (int ch = 0; ch < nch; ++ch)
        dry.copyFrom (ch, 0, buffer, ch, 0, n);

    // Input gain
    inSmooth.setTargetValue (Decibels::decibelsToGain (inGain->load()));
    if (inSmooth.isSmoothing() || std::abs (inSmooth.getCurrentValue() - 1.0f) > 1e-6f)
        inSmooth.applyGain (buffer, n);

    const bool analyze = analyzerActive.load();
    if (analyze) pushAnalyzer (preFifo, L, R, n);

    // ---- EQ bands (always run, even when bypassed, so un-bypassing is seamless) ----
    const float scale = gainScale->load() * 0.01f;
    const double smoothA = 1.0 - std::exp (-(double) kSub / (sr * 0.015));

    for (int start = 0; start < n; start += kSub)
    {
        const int len = jmin (kSub, n - start);
        for (int b = 0; b < kNumBands; ++b)
        {
            const auto& p = bp[(size_t) b];
            eq::BandSettings s;
            s.active = p.used->load() > 0.5f && p.on->load() > 0.5f;
            s.type   = (int) p.type->load();
            s.slope  = (int) p.slope->load();
            s.mode   = (int) p.stereo->load();
            s.freq   = p.freq->load();
            s.gainDb = p.gain->load() * scale;
            s.q      = p.q->load();
            s.dynOn          = p.dynOn->load() > 0.5f;
            s.dynRangeDb     = p.dyn->load() * scale;
            s.dynThresholdDb = p.thr->load();
            s.attackMs       = p.atk->load();
            s.releaseMs      = p.rel->load();
            s.rms            = p.det->load() > 0.5f;
            s.external       = p.src->load() > 0.5f;
            bands[(size_t) b].process (s, L + start, R != nullptr ? R + start : nullptr, len, smoothA,
                                       scL != nullptr ? scL + start : nullptr, scR != nullptr ? scR + start : nullptr);
        }
    }
    for (int b = 0; b < kNumBands; ++b)
        dynGainDb[(size_t) b].store ((float) bands[(size_t) b].currentDynamicDb());

    // Solo: listen to the region of one band (crossfaded in / out)
    {
        eq::SoloTarget t;
        const int sb = soloBand.load();
        if (sb >= 0 && sb < kNumBands && bp[(size_t) sb].used->load() > 0.5f)
        {
            const auto& p = bp[(size_t) sb];
            t.band = sb;
            t.type = (int) p.type->load();
            t.mode = (int) p.stereo->load();
            t.freq = p.freq->load();
            t.q    = p.q->load();
        }
        solo.process (t, L, R, n, 1.0 - std::exp (-(double) n / (sr * 0.015)));
    }

    // Output gain
    outSmooth.setTargetValue (Decibels::decibelsToGain (outGain->load()));
    if (outSmooth.isSmoothing() || std::abs (outSmooth.getCurrentValue() - 1.0f) > 1e-6f)
        outSmooth.applyGain (buffer, n);

    // ---- global bypass: linear crossfade processed -> dry ----
    bypassMix.setTargetValue (forceBypass || bypass->load() > 0.5f ? 1.0f : 0.0f);
    if (bypassMix.isSmoothing())
    {
        for (int i = 0; i < n; ++i)
        {
            const float m = bypassMix.getNextValue();
            for (int ch = 0; ch < nch; ++ch)
            {
                float* d = buffer.getWritePointer (ch);
                d[i] += (dry.getSample (ch, i) - d[i]) * m;
            }
        }
    }
    else if (bypassMix.getCurrentValue() > 0.5f)
    {
        for (int ch = 0; ch < nch; ++ch)
            buffer.copyFrom (ch, 0, dry, ch, 0, n);   // fully bypassed: bit-exact input
    }

    // Output level meter: keep the highest peak until the GUI reads it
    for (int ch = 0; ch < jmin (2, nch); ++ch)
    {
        const float pk = buffer.getMagnitude (ch, 0, n);
        float prev = outPeak[(size_t) ch].load (std::memory_order_relaxed);
        while (pk > prev && ! outPeak[(size_t) ch].compare_exchange_weak (prev, pk, std::memory_order_relaxed)) {}
    }
    if (nch == 1) outPeak[1].store (outPeak[0].load (std::memory_order_relaxed), std::memory_order_relaxed);

    if (analyze) pushAnalyzer (postFifo, L, R, n);
}

void PrismEQProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", kStateVersion, nullptr);

    // Write every parameter value explicitly. JUCE omits values that were never changed,
    // which would make old projects silently follow a default changed in a later version.
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
        {
            auto child = state.getChildWithProperty ("id", rp->paramID);
            if (! child.isValid())
            {
                child = ValueTree ("PARAM");
                child.setProperty ("id", rp->paramID, nullptr);
                state.appendChild (child, nullptr);
            }
            child.setProperty ("value", rp->convertFrom0to1 (rp->getValue()), nullptr);
        }
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PrismEQProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    const auto tree = ValueTree::fromXml (*xml);
    const int version = tree.getProperty ("stateVersion", 1);   // 1.0.0 saved no version

    apvts.replaceState (tree);

    // Parameters missing from an older state go back to their default value
    // instead of keeping whatever the instance had before.
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
            if (! tree.getChildWithProperty ("id", rp->paramID).isValid())
                rp->setValueNotifyingHost (rp->getDefaultValue());

    // v1/v2 -> v3: a band was dynamic whenever its range was non-zero. v3 has an explicit
    // "Dynamique" switch, so turn it on for those bands to keep old projects sounding the same.
    if (version < 3)
    {
        for (int b = 0; b < kNumBands; ++b)
        {
            const auto child = tree.getChildWithProperty ("id", params::bandId (b, "dyn"));
            const float range = child.isValid() ? (float) child.getProperty ("value", 0.0f) : 0.0f;
            if (std::abs (range) > 0.05f)
                if (auto* p = apvts.getParameter (params::bandId (b, "dynon")))
                    p->setValueNotifyingHost (1.0f);
        }
    }
}

AudioProcessorEditor* PrismEQProcessor::createEditor() { return new PrismEQEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PrismEQProcessor(); }
