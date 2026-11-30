#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

PrismEQProcessor::PrismEQProcessor()
    : AudioProcessor (BusesProperties().withInput ("Input", AudioChannelSet::stereo(), true)
                                       .withOutput ("Output", AudioChannelSet::stereo(), true)),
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
    return out == layouts.getMainInputChannelSet();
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

    const int nch = jmin (2, buffer.getNumChannels());
    if (nch == 0 || n == 0) return;

    // Split large host blocks so the preallocated dry buffer is always big enough
    for (int start = 0; start < n; start += kMaxChunk)
    {
        AudioBuffer<float> view (buffer.getArrayOfWritePointers(), nch, start, jmin (kMaxChunk, n - start));
        processChunk (view, forceBypass);
    }
}

void PrismEQProcessor::processChunk (AudioBuffer<float>& buffer, bool forceBypass)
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
            s.dynRangeDb     = p.dyn->load() * scale;
            s.dynThresholdDb = p.thr->load();
            bands[(size_t) b].process (s, L + start, R != nullptr ? R + start : nullptr, len, smoothA);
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
    ignoreUnused (version);  // no format conversion needed yet (v1 -> v2 only adds parameters)

    apvts.replaceState (tree);

    // Parameters missing from an older state go back to their default value
    // instead of keeping whatever the instance had before.
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
            if (! tree.getChildWithProperty ("id", rp->paramID).isValid())
                rp->setValueNotifyingHost (rp->getDefaultValue());
}

AudioProcessorEditor* PrismEQProcessor::createEditor() { return new PrismEQEditor (*this); }

AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PrismEQProcessor(); }
