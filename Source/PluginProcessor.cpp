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
        dynHoldDb[(size_t) b].store (0.0f);
        detPeakDb[(size_t) b].store (-200.0f);
        detFitDb[(size_t) b].store (-200.0f);
        detHeardAt[(size_t) b] = overAt[(size_t) b] = -1000;
    }
    outGain      = apvts.getRawParameterValue ("output");
    inGain       = apvts.getRawParameterValue ("input");
    bypass       = apvts.getRawParameterValue ("bypass");
    gainScale    = apvts.getRawParameterValue ("scale");
    analyzerMode = apvts.getRawParameterValue ("analyzer");
    displayRange = apvts.getRawParameterValue ("range");
    bypassParam  = apvts.getParameter ("bypass");
    autoGain     = apvts.getRawParameterValue ("autogain");
    invert       = apvts.getRawParameterValue ("invert");
    characterMode = apvts.getRawParameterValue ("character");
    // zero added latency, efficient for long kernels (head of 256 samples, rest in larger partitions)
    convDirect = std::make_unique<dsp::Convolution> (dsp::Convolution::NonUniform { 1024 }, convQueue);
    convCross  = std::make_unique<dsp::Convolution> (dsp::Convolution::NonUniform { 1024 }, convQueue);
    addListener (&gestureListener);
    instanceNumber = hub->add (this);
    startTimerHz (20);
}

//==============================================================================
// Natural / Linear phase: kernel design on the message thread

void PrismEQProcessor::updatePhaseEngine (bool force)
{
    const int mode = (int) apvts.getRawParameterValue ("phasemode")->load();
    const int res  = (int) apvts.getRawParameterValue ("linres")->load();
    const double rate = currentSampleRate.load();
    const int N = mode == 2 ? (4096 << jlimit (0, 2, res)) : (rate > 50000.0 ? 16384 : 8192);
    const float scale = gainScale->load() * 0.01f;

    // spectral dynamics adds its own latency when at least one band uses it
    bool spectralOn = false;
    for (auto& p : bp)
        spectralOn = spectralOn || (p.used->load() > 0.5f && p.on->load() > 0.5f && p.dynOn->load() > 0.5f
                                    && (int) p.det->load() == 2 && eq::hasGain ((int) p.type->load()) && std::abs (p.dyn->load()) > 0.05f);

    // everything the kernels and the latency depend on
    std::vector<float> key { (float) mode, (float) N, (float) rate, spectralOn ? 1.0f : 0.0f };
    std::vector<eq::FirBand> firBands;
    if (mode != 0)
        for (int b = 0; b < kNumBands; ++b)
        {
            const auto& p = bp[(size_t) b];
            if (p.used->load() < 0.5f || p.on->load() < 0.5f || (int) p.type->load() == eq::AllPass) continue;
            eq::FirBand fb;
            fb.type = (int) p.type->load(); fb.slope = eq::Slope (p.slope->load()); fb.mode = (int) p.stereo->load();
            fb.freq = p.freq->load(); fb.gainDb = p.gain->load() * scale; fb.q = p.q->load();
            firBands.push_back (fb);
            key.insert (key.end(), { (float) fb.type, (float) fb.slope.db, (float) fb.mode, (float) fb.freq, (float) fb.gainDb, (float) fb.q });
        }

    if (! force && key == lastFirKey) return;
    const bool configChanged = force || lastFirKey.size() < 4 || key[0] != lastFirKey[0] || key[1] != lastFirKey[1]
                               || key[2] != lastFirKey[2] || key[3] != lastFirKey[3];
    lastFirKey = key;

    int latency = 0;
    if (mode != 0)
    {
        const auto k = eq::designFir (firBands, rate, N, mode == 2);
        // one extra zero sample in linear phase: the audio thread can then tell the kernels of the two
        // modes apart by their length (see awaitKernel)
        const int irSize = N + (mode == 2 ? 1 : 0);
        pubIrSize.store (irSize);
        pubCrossIrSize.store (k.cross ? irSize : 0);
        auto toBuffer = [N, irSize] (const std::vector<float>& a, const std::vector<float>& b)
        {
            AudioBuffer<float> buf (2, irSize);
            buf.clear();
            buf.copyFrom (0, 0, a.data(), N);
            buf.copyFrom (1, 0, b.data(), N);
            return buf;
        };
        convDirect->loadImpulseResponse (toBuffer (k.ll, k.rr), rate, dsp::Convolution::Stereo::yes,
                                         dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
        if (k.cross)
        {
            // the cross engine is fed with (R, L): its outputs are rl*R (to L) and lr*L (to R)
            convCross->loadImpulseResponse (toBuffer (k.rl, k.lr), rate, dsp::Convolution::Stereo::yes,
                                            dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
            crossActive.store (true);
            lastCrossAt = ticks;
        }
        else if (crossActive.load())
        {
            AudioBuffer<float> silence (2, 64);
            silence.clear();
            convCross->loadImpulseResponse (std::move (silence), rate, dsp::Convolution::Stereo::yes,
                                            dsp::Convolution::Trim::no, dsp::Convolution::Normalise::no);
        }
        latency = k.latency;
    }

    if (configChanged)
    {
        const int total = latency + (spectralOn ? eq::SpectralDynamics::latency() : 0);
        pubMode.store (mode);
        pubFirLatency.store (latency);
        pubSpectral.store (spectralOn);
        pubLatency.store (total);
        pubSerial.fetch_add (1, std::memory_order_release);
        if (getLatencySamples() != total) setLatencySamples (total);
    }
}

//==============================================================================
// Other instances

String PrismEQProcessor::automaticName() const
{
    const ScopedLock sl (trackNameLock);
    return trackName.isNotEmpty() ? trackName : "PrismEQ " + String (instanceNumber);
}

String PrismEQProcessor::getInstanceName() const
{
    const auto custom = apvts.state.getProperty ("instanceName", "").toString();
    return custom.isNotEmpty() ? custom : automaticName();
}

void PrismEQProcessor::setInstanceName (const String& n)
{
    const auto name = n.trim().substring (0, 40);
    if (name.isEmpty() || name == automaticName()) apvts.state.removeProperty ("instanceName", nullptr);
    else apvts.state.setProperty ("instanceName", name, nullptr);
}

void PrismEQProcessor::updateTrackProperties (const TrackProperties& p)
{
    const ScopedLock sl (trackNameLock);
    trackName = p.name.trim();
}

eq::CollisionMeter::Levels PrismEQProcessor::sharedLevels() const
{
    eq::CollisionMeter::Levels l;
    const double rate = currentSampleRate.load();
    for (int i = 0; i < eq::CollisionMeter::size; ++i)
        l[(size_t) i] = shared.levelAt (jmin (eq::CollisionMeter::freqAt (i), rate * 0.49), rate);
    return l;
}

PrismEQProcessor::~PrismEQProcessor()
{
    hub->remove (this);      // first: windows of other instances may be showing this one
    stopTimer();
    removeListener (&gestureListener);
}

// Loudness change of the static EQ curve, averaged in power over 20 Hz - 20 kHz with equal
// weight per octave (the spectrum of pink noise, close to the average spectrum of music).
// Auto gain applies the opposite. Dynamic movements are not compensated (they are momentary);
// L/R/M/S bands are counted as if they acted on the whole signal.
float PrismEQProcessor::computeAutoGainDb (const std::array<BandParams, kNumBands>& bands, float scale, double sampleRate)
{
    std::array<eq::Cascade, kNumBands> cas;
    std::array<bool, kNumBands> active {};
    bool any = false;
    for (int b = 0; b < kNumBands; ++b)
    {
        const auto& p = bands[(size_t) b];
        active[(size_t) b] = p.used->load() > 0.5f && p.on->load() > 0.5f;
        if (! active[(size_t) b]) continue;
        any = true;
        cas[(size_t) b] = eq::design ((int) p.type->load(), p.freq->load(), p.gain->load() * scale, p.q->load(), eq::Slope (p.slope->load()), sampleRate);
    }
    if (! any) return 0.0f;

    constexpr int pointsPerOctave = 12;
    const double fLo = 20.0, fHi = jmin (20000.0, sampleRate * 0.49);
    const int n = (int) (std::log2 (fHi / fLo) * pointsPerOctave);
    double meanPow = 0.0;
    for (int i = 0; i <= n; ++i)
    {
        const double f = fLo * std::pow (2.0, i / (double) pointsPerOctave);
        double db = 0.0;
        for (int b = 0; b < kNumBands; ++b)
            if (active[(size_t) b]) db += eq::magnitudeDb (cas[(size_t) b], f, sampleRate);
        meanPow += std::pow (10.0, db / 10.0);
    }
    meanPow /= (n + 1);
    return (float) jlimit (-24.0, 24.0, -10.0 * std::log10 (jmax (meanPow, 1e-6)));
}

void PrismEQProcessor::timerCallback()
{
    if (hub->watchers.load() > 0)   // a window compares the tracks: share this instance's spectrum
    {
        eq::AnalyzerSettings s;
        s.order = 12; s.speed = 1; s.smoothOct = 1.0 / 6.0; s.tiltDb = 4.5;
        shared.pull (shareFifo);
        shared.compute (currentSampleRate.load(), s);
    }
    autoGainDb.store (computeAutoGainDb (bp, gainScale->load() * 0.01f, currentSampleRate.load()));
    ++ticks;
    updateDynamicHelper();
    updatePhaseEngine (false);
    // the cross engine keeps running 0.5 s after its last use, so its fade-out can finish
    if (crossActive.load() && ticks - lastCrossAt > 10 && pubMode.load() != 0)
    {
        bool needed = false;
        for (auto& p : bp)
            needed = needed || (p.used->load() > 0.5f && p.on->load() > 0.5f && (int) p.stereo->load() >= eq::MidOnly
                                && (int) p.type->load() != eq::AllPass);
        if (! needed) crossActive.store (false);
        else lastCrossAt = ticks;
    }
}

//==============================================================================
// Undo / redo, A/B

UndoHistory::Snapshot PrismEQProcessor::snapshot() const
{
    UndoHistory::Snapshot s;
    for (auto* p : getParameters()) s.push_back (p->getValue());
    return s;
}

void PrismEQProcessor::applySnapshot (const UndoHistory::Snapshot& s)
{
    const ScopedValueSetter<bool> guard (applyingSnapshot, true);
    const auto& ps = getParameters();
    for (int i = 0; i < jmin (ps.size(), (int) s.size()); ++i)
    {
        auto* rp = dynamic_cast<RangedAudioParameter*> (ps[i]);
        if (rp == nullptr || rp->paramID == "bypass" || rp->paramID == "analyzer" || rp->paramID == "range") continue;
        if (rp->getValue() != s[(size_t) i]) rp->setValueNotifyingHost (s[(size_t) i]);
    }
}

void PrismEQProcessor::captureUndo()
{
    if (! applyingSnapshot)
        history.push (snapshot(), Time::getMillisecondCounterHiRes());
}

void PrismEQProcessor::undo() { if (history.canUndo()) applySnapshot (history.undo (snapshot())); }
void PrismEQProcessor::redo() { if (history.canRedo()) applySnapshot (history.redo (snapshot())); }

void PrismEQProcessor::toggleAB()
{
    captureUndo();
    auto current = stateToXml();
    if (otherSlot == nullptr) otherSlot = std::make_unique<XmlElement> (*current);   // first use: B starts as a copy of A
    const XmlElement target (*otherSlot);
    otherSlot = std::move (current);
    {
        const ScopedValueSetter<bool> guard (applyingSnapshot, true);
        loadStateXml (target);
    }
    slotIsB = ! slotIsB;
}

void PrismEQProcessor::copyToOtherSlot()
{
    otherSlot = stateToXml();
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
    spectral.prepare (sr);
    character.prepare (sr, kMaxChunk);
    charRef.setSize (2, kMaxChunk);
    dry.setSize (2, kMaxChunk);

    // phase engine: load the kernels for the current settings, then prepare (makes them active)
    updatePhaseEngine (true);
    const dsp::ProcessSpec spec { sampleRate, (uint32) kMaxChunk, 2 };
    convDirect->prepare (spec);
    convCross->prepare (spec);
    crossBuf.setSize (2, kMaxChunk);
    dryDelay.prepare (8192 + eq::SpectralDynamics::latency(), kMaxChunk);
    scDelay.prepare (8192 + eq::SpectralDynamics::latency(), kMaxChunk);
    activeMode = pubMode.load();
    activeLatency = pubLatency.load();
    activeFirLatency = pubFirLatency.load();
    activeSpectral = pubSpectral.load();
    activeSerial = pubSerial.load();
    switching = false;
    modeFade.reset (sampleRate, 0.015);
    modeFade.setCurrentAndTargetValue (1.0f);
    outSmooth.reset (sampleRate, 0.05);
    autoGainDb.store (computeAutoGainDb (bp, gainScale->load() * 0.01f, sampleRate));
    outSmooth.setCurrentAndTargetValue (outputTarget());
    inSmooth.reset (sampleRate, 0.05);
    inSmooth.setCurrentAndTargetValue (unityGain (inGain->load()));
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
                            scPtr[1] != nullptr && scPtr[1] != scPtr[0] ? scPtr[1] + start : nullptr, forceBypass);
    }
}

void PrismEQProcessor::processChunk (AudioBuffer<float>& buffer, float* scL, float* scR, bool forceBypass)
{
    const int n = buffer.getNumSamples();
    const int nch = buffer.getNumChannels();
    float* L = buffer.getWritePointer (0);
    float* R = nch > 1 ? buffer.getWritePointer (1) : nullptr;

    // ---- phase mode change: fade the processed signal out, switch, fade back in ----
    const int serial = pubSerial.load (std::memory_order_acquire);
    if (serial != activeSerial && ! switching)
    {
        switching = true;
        modeFade.setTargetValue (0.0f);
    }
    if (switching && modeFade.getCurrentValue() <= 0.0f && ! modeFade.isSmoothing())
    {
        activeMode = pubMode.load();
        activeLatency = pubLatency.load();
        activeFirLatency = pubFirLatency.load();
        activeSpectral = pubSpectral.load();
        activeSerial = serial;
        switching = false;
        convDirect->reset();
        convCross->reset();
        spectral.reset();
        dryDelay.clear();
        scDelay.clear();
        // a delaying engine (linear FIR, spectral STFT) only outputs sound `latency` samples after
        // its reset: stay muted until then, so the sound fades in instead of starting abruptly
        holdSilence = activeLatency;
        // the new kernel is prepared by a background thread: never fade in before it has arrived
        awaitKernel = activeMode != 0 ? (int) (2.0 * sr) : 0;
    }
    if (! switching && modeFade.getTargetValue() < 1.0f)
    {
        if (awaitKernel > 0)
        {
            const int cross = pubCrossIrSize.load();
            if (convDirect->getCurrentIRSize() == pubIrSize.load() && (cross == 0 || convCross->getCurrentIRSize() == cross))
            {
                // it starts empty (silent for its latency) and JUCE fades the previous one out over 50 ms
                awaitKernel = 0;
                holdSilence = jmax (activeLatency, (int) (0.05 * sr));
            }
            else awaitKernel -= n;
        }
        else if (holdSilence <= 0) modeFade.setTargetValue (1.0f);
        else holdSilence -= n;
    }
    const bool fir = activeMode != 0;

    // A NaN/Inf from upstream would poison the filter states forever: replace it by silence.
    for (int ch = 0; ch < nch; ++ch)
    {
        float* d = buffer.getWritePointer (ch);
        for (int i = 0; i < n; ++i)
            if (! std::isfinite (d[i])) d[i] = 0.0f;
    }

    // Keep the untouched input for the bypass crossfade; in linear phase it is delayed by the
    // reported latency so bypassing does not shift the audio in time.
    for (int ch = 0; ch < nch; ++ch)
        dry.copyFrom (ch, 0, buffer, ch, 0, n);
    dryDelay.process (dry.getArrayOfWritePointers(), nch, n, activeLatency);

    // the sidechain must be delayed like the main signal, or dynamic bands would react early
    {
        float* sc[2] = { scL, scR };
        // aligned with the main signal where the dynamic bands listen (after the FIR, before the spectral stage)
        if (scL != nullptr) scDelay.process (sc, scR != nullptr ? 2 : 1, n, activeFirLatency);
        if (scR == nullptr) scR = scL;
    }
    if (scL != nullptr)
    {
        const float pk = jmax (FloatVectorOperations::findMaximum (scL, n), -FloatVectorOperations::findMinimum (scL, n),
                               FloatVectorOperations::findMaximum (scR, n), -FloatVectorOperations::findMinimum (scR, n));
        if (pk > scPeak.load (std::memory_order_relaxed)) scPeak.store (pk, std::memory_order_relaxed);
    }
    if (scL != nullptr && analyzerActive.load()) pushAnalyzer (scFifo, scL, scR != scL ? scR : nullptr, n);

    // Input gain
    inSmooth.setTargetValue (unityGain (inGain->load()));
    if (inSmooth.isSmoothing() || std::abs (inSmooth.getCurrentValue() - 1.0f) > 1e-6f)
        inSmooth.applyGain (buffer, n);

    const bool analyze = analyzerActive.load();
    if (analyze) pushAnalyzer (preFifo, L, R, n);

    // ---- Natural / Linear phase: static curve as FIR convolution ----
    if (fir)
    {
        const bool cross = R != nullptr && crossActive.load();
        if (cross)
        {
            crossBuf.copyFrom (0, 0, R, n);   // cross engine input is (R, L)
            crossBuf.copyFrom (1, 0, L, n);
        }
        {
            dsp::AudioBlock<float> block (buffer);
            convDirect->process (dsp::ProcessContextReplacing<float> (block));
        }
        if (cross)
        {
            dsp::AudioBlock<float> block (crossBuf.getArrayOfWritePointers(), 2, (size_t) n);
            convCross->process (dsp::ProcessContextReplacing<float> (block));
            FloatVectorOperations::add (L, crossBuf.getReadPointer (0), n);
            FloatVectorOperations::add (R, crossBuf.getReadPointer (1), n);
        }
    }

    // ---- EQ bands (always run, even when bypassed, so un-bypassing is seamless) ----
    const float scale = gainScale->load() * 0.01f;
    const double smoothA = 1.0 - std::exp (-(double) kSub / (sr * 0.015));

    std::array<float, kNumBands> detLevel;
    detLevel.fill (-200.0f);
    for (int start = 0; start < n; start += kSub)
    {
        const int len = jmin (kSub, n - start);
        for (int b = 0; b < kNumBands; ++b)
        {
            const auto& p = bp[(size_t) b];
            eq::BandSettings s;
            s.active = p.used->load() > 0.5f && p.on->load() > 0.5f;
            s.type   = (int) p.type->load();
            s.slope  = eq::Slope (p.slope->load());
            s.mode   = (int) p.stereo->load();
            s.freq   = p.freq->load();
            s.gainDb = p.gain->load() * scale;
            s.q      = p.q->load();
            s.dynOn          = p.dynOn->load() > 0.5f;
            s.dynRangeDb     = p.dyn->load() * scale;
            s.dynThresholdDb = p.thr->load();
            s.attackMs       = p.atk->load();
            s.releaseMs      = p.rel->load();
            s.rms            = (int) p.det->load() == 1;
            if ((int) p.det->load() == 2) s.dynOn = false;   // spectral: handled by the STFT stage below
            s.external       = p.src->load() > 0.5f;
            s.scAuto         = p.scAuto->load() > 0.5f;
            s.scFreq         = p.scFreq->load();
            s.scQ            = p.scQ->load();
            if (fir && s.type != eq::AllPass)
            {
                // the static curve is in the FIR; the IIR band only carries the dynamic movement
                // (all-pass bands are phase tools and always stay IIR)
                if (s.dynOn && eq::hasGain (s.type) && std::abs (s.dynRangeDb) > 0.05) s.gainDb = 0.0;
                else s.active = false;
            }
            bands[(size_t) b].process (s, L + start, R != nullptr ? R + start : nullptr, len, smoothA,
                                       scL != nullptr ? scL + start : nullptr, scR != nullptr ? scR + start : nullptr);
            if (s.dynOn) detLevel[(size_t) b] = jmax (detLevel[(size_t) b], (float) bands[(size_t) b].currentDetectorDb());
        }
    }
    for (int b = 0; b < kNumBands; ++b)
    {
        const float d = (float) bands[(size_t) b].currentDynamicDb();
        dynGainDb[(size_t) b].store (d);
        float held = dynHoldDb[(size_t) b].load (std::memory_order_relaxed);
        while (std::abs (d) > std::abs (held) && ! dynHoldDb[(size_t) b].compare_exchange_weak (held, d, std::memory_order_relaxed)) {}
    }

    // Spectral dynamics: per-frequency reduction / expansion inside the spectral bands
    if (activeSpectral)
    {
        for (int b = 0; b < kNumBands; ++b)
        {
            const auto& p = bp[(size_t) b];
            auto& sb = specBands[(size_t) b];
            const int type = (int) p.type->load();
            sb.active = p.used->load() > 0.5f && p.on->load() > 0.5f && p.dynOn->load() > 0.5f && (int) p.det->load() == 2
                        && eq::hasGain (type) && std::abs (p.dyn->load()) > 0.05f;
            if (! sb.active) continue;
            const bool manual = p.scAuto->load() < 0.5f;   // the detector filter sets the region the band listens to
            sb.type = manual ? eq::Bell : type;
            sb.freq = manual ? p.scFreq->load() : p.freq->load();
            sb.q    = manual ? p.scQ->load() : p.q->load();
            sb.rangeDb = p.dyn->load() * scale;
            sb.thresholdDb = p.thr->load();
            sb.attackMs = p.atk->load();
            sb.releaseMs = p.rel->load();
            sb.intensity = p.specInt->load() * 0.01;
            sb.external = p.src->load() > 0.5f;
        }
        spectral.process (L, R, scL, scR, n, specBands);
    }

    // detector levels, for the threshold meter and the automatic threshold
    for (int b = 0; b < kNumBands; ++b)
    {
        float lv = detLevel[(size_t) b];
        if (activeSpectral && specBands[(size_t) b].active) lv = spectral.levelDb[(size_t) b].load (std::memory_order_relaxed);
        for (auto* a : { &detPeakDb[(size_t) b], &detFitDb[(size_t) b] })
            if (lv > a->load (std::memory_order_relaxed)) a->store (lv, std::memory_order_relaxed);
    }

    // Character: analog-style coloration of what the EQ changed. Reference = the input after the
    // input gain, delayed like the processed signal (an approximate reference only changes how much
    // coloration there is, never the EQ itself: only the saturation error is added).
    {
        const float ig = inSmooth.getCurrentValue();
        for (int ch = 0; ch < nch; ++ch)
            FloatVectorOperations::multiply (charRef.getWritePointer (ch), dry.getReadPointer (ch), ig, n);
        character.process (L, R, charRef.getReadPointer (0), R != nullptr ? charRef.getReadPointer (1) : nullptr, n,
                           (int) characterMode->load());
    }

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
    // Output stage: output gain x auto gain x polarity. The linear ramp makes a polarity
    // flip pass smoothly through zero (50 ms) instead of jumping: no click.
    outSmooth.setTargetValue (outputTarget());
    if (outSmooth.isSmoothing() || std::abs (outSmooth.getCurrentValue() - 1.0f) > 1e-6f)
        outSmooth.applyGain (buffer, n);

    // phase mode switch fade (processed signal only)
    if (modeFade.isSmoothing() || modeFade.getCurrentValue() < 1.0f)
        modeFade.applyGain (buffer, n);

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
    if (hub->watchers.load (std::memory_order_relaxed) > 0) pushAnalyzer (shareFifo, L, R, n);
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

std::unique_ptr<XmlElement> PrismEQProcessor::stateToXml()
{
    MemoryBlock mb;
    getStateInformation (mb);
    return getXmlFromBinary (mb.getData(), (int) mb.getSize());
}

void PrismEQProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    applyStateTree (ValueTree::fromXml (*xml));
}

void PrismEQProcessor::loadStateXml (const XmlElement& xml)
{
    if (! xml.hasTagName (apvts.state.getType())) return;
    captureUndo();
    auto tree = ValueTree::fromXml (xml);
    tree.removeProperty ("instanceName", nullptr);     // the name belongs to the track, not to the preset

    // A preset changes the sound, not the session: keep the current bypass,
    // analyzer / display choices and view preferences.
    for (auto* id : { "bypass", "analyzer", "range" })
        if (auto* rp = apvts.getParameter (id))
        {
            auto child = tree.getChildWithProperty ("id", id);
            if (child.isValid()) child.setProperty ("value", rp->convertFrom0to1 (rp->getValue()), nullptr);
        }
    for (int i = 0; i < apvts.state.getNumProperties(); ++i)
    {
        const auto name = apvts.state.getPropertyName (i);
        if (name.toString() != "stateVersion" && name.toString() != "presetName")
            tree.setProperty (name, apvts.state.getProperty (name), nullptr);
    }
    applyStateTree (tree);
}

void PrismEQProcessor::resetToDefaults()
{
    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
            if (rp->paramID != "bypass" && rp->paramID != "analyzer" && rp->paramID != "range")
                rp->setValueNotifyingHost (rp->getDefaultValue());
}

int PrismEQProcessor::getNumPrograms() { return (int) factory::presets().size(); }

const String PrismEQProcessor::getProgramName (int index)
{
    const auto& list = factory::presets();
    return isPositiveAndBelow (index, (int) list.size()) ? String::fromUTF8 (list[(size_t) index].name) : String();
}

void PrismEQProcessor::setCurrentProgram (int index)
{
    if (! isPositiveAndBelow (index, getNumPrograms())) return;
    // Hosts may change programs from any thread; parameters are changed on the message thread.
    if (MessageManager::existsAndIsCurrentThread())
        applyFactoryPreset (index);
    else
        MessageManager::callAsync ([safe = WeakReference<PrismEQProcessor> (this), index]
        {
            if (auto* p = safe.get()) p->applyFactoryPreset (index);
        });
}

void PrismEQProcessor::applyFactoryPreset (int index)
{
    const auto& list = factory::presets();
    if (! isPositiveAndBelow (index, (int) list.size())) return;
    currentProgram = index;

    captureUndo();
    const ScopedValueSetter<bool> guard (applyingSnapshot, true);   // one undo step for the whole preset
    resetToDefaults();
    auto set = [this] (int b, const char* n, float v)
    {
        if (auto* p = apvts.getParameter (params::bandId (b, n)))
            p->setValueNotifyingHost (p->convertTo0to1 (v));
    };
    int b = 0;
    for (const auto& band : list[(size_t) index].bands)
    {
        set (b, "type", (float) band.type);  set (b, "freq", band.freq);
        set (b, "gain", band.gain);          set (b, "q", band.q);
        set (b, "slope", (float) eq::slopeFromIndex (band.slope).db);
        if (band.dyn)
        {
            set (b, "dynon", 1.0f);   set (b, "dyn", band.range);  set (b, "thr", band.threshold);
            set (b, "atk", band.attackMs); set (b, "rel", band.releaseMs);
        }
        set (b, "used", 1.0f);
        ++b;
    }
    setPresetName (index == 0 ? String() : String::fromUTF8 (list[(size_t) index].name));
}

void PrismEQProcessor::applyStateTree (const ValueTree& source)
{
    auto tree = source.createCopy();
    const int version = tree.getProperty ("stateVersion", 1);   // 1.0.0 saved no version

    // up to v8: the slope was a step index, and only cuts used it. Convert the index to dB/oct, and
    // give every other shape the 12 dB/oct it really had, so that old projects sound the same.
    if (version < 9)
        for (int b = 0; b < kNumBands; ++b)
        {
            auto slope = tree.getChildWithProperty ("id", params::bandId (b, "slope"));
            if (! slope.isValid()) continue;
            const int type = (int) tree.getChildWithProperty ("id", params::bandId (b, "type")).getProperty ("value", 0);
            slope.setProperty ("value", eq::isCut (type) ? eq::slopeFromIndex ((int) slope.getProperty ("value", 1)).db : 12.0, nullptr);
        }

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
