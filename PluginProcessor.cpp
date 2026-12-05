#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "RiserEngine.h"

using namespace juce;

void RiserRenderThread::run() { owner.renderLoop(); }

//==============================================================================
KeneVocalRiserAudioProcessor::KeneVocalRiserAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  AudioChannelSet::stereo(), true)
                        .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "KENE_VOCAL_RISER", kene::createParameterLayout()),
      renderThread (*this)
{
    swellRaw  = apvts.getRawParameterValue (kene::ids::swell);
    spaceRaw  = apvts.getRawParameterValue (kene::ids::space);
    recRaw    = apvts.getRawParameterValue (kene::ids::rec);
    modeRaw   = apvts.getRawParameterValue (kene::ids::mode);
    selLenRaw = apvts.getRawParameterValue (kene::ids::sellen);
    selEndRaw = apvts.getRawParameterValue (kene::ids::selend);
    normRaw   = apvts.getRawParameterValue (kene::ids::normalize);
    trigRaw   = apvts.getRawParameterValue (kene::ids::trigger);

    renderThread.startThread();
    startTimerHz (30);
}

KeneVocalRiserAudioProcessor::~KeneVocalRiserAudioProcessor()
{
    stopTimer();
    renderThread.stopThread (3000);
}

bool KeneVocalRiserAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in  = layouts.getMainInputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    return in == out;
}

//==============================================================================
void KeneVocalRiserAudioProcessor::prepareToPlay (double sr, int)
{
    const bool rateChanged = std::abs (sr - currentRate.load()) > 0.5;
    currentRate.store (sr);

    const int len = (int) std::ceil (kene::historySeconds * sr) + 1;

    {
        const ScopedLock sl (sourceLock);
        if (history.getNumSamples() != len)
        {
            history.setSize (2, len, false, true, false);          // allocation: not the audio thread
            captureScratch.setSize (2, len, false, true, false);
            writeIndex = 0;
        }
    }
    captureState.store (Idle);

    if (rateChanged)
        clearAllAudio();         // stored audio belongs to the old sample rate
}

void KeneVocalRiserAudioProcessor::clearAllAudio()
{
    playing.store (false);
    std::unique_ptr<AudioBuffer<float>> a, b;
    {
        const SpinLock::ScopedLockType sl (audioLock);
        a.swap (audioRiser);
        b.swap (pendingRiser);
        pendingFlag.store (false);
        riserSamples.store (0);
    }
    hasSource.store (false);
    {
        const ScopedLock sl (uiLock);
        displayData = {};
        uiRiser.setSize (0, 0);
        displayVersion.store (displayVersion.load() + 1);
    }
}

//==============================================================================
// AUDIO THREAD - no allocation, no blocking locks.
void KeneVocalRiserAudioProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numIn      = getTotalNumInputChannels();
    const int numOut     = jmin (getTotalNumOutputChannels(), buffer.getNumChannels());

    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, numSamples);

    // ---- host info ----
    bool hostIsPlaying = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            if (auto b = pos->getBpm())
            {
                const double v = *b;
                if (std::isfinite (v) && v >= 20.0 && v <= 999.0)      // ignore garbage tempos from the host
                    hostBpm.store (v);
            }
            hostIsPlaying = pos->getIsPlaying();
        }

    // ---- a riser that finished rendering while the old one was playing goes live as soon as playback is idle ----
    if (pendingFlag.load (std::memory_order_acquire) && (! playing.load() || playPos.load() == 0))
    {
        const SpinLock::ScopedTryLockType lock (audioLock);
        if (lock.isLocked() && pendingFlag.load())
        {
            audioRiser.swap (pendingRiser);                     // old riser parks in pendingRiser; the render thread frees it
            riserSamples.store (audioRiser != nullptr ? audioRiser->getNumSamples() : 0);
            pendingFlag.store (false, std::memory_order_release);
        }
    }

    // ON PLAY mode: fire the riser when the host transport starts
    if (hostIsPlaying && ! wasHostPlaying && modeRaw->load() > 0.5f)
        startPlayback();
    wasHostPlaying = hostIsPlaying;

    // host-automatable capture trigger (rising edge); the message thread resets it to 0 afterwards
    const bool trig = trigRaw->load() > 0.5f;
    if (trig && ! wasTrigger) { requestCapture(); triggerSeen.store (true); }
    wasTrigger = trig;

    const int histLen = history.getNumSamples();

    // ---- 1. capture request: snapshot the history as it is BEFORE this block, so the capture ends
    //         at the moment the request was noticed and never contains audio from after the key press ----
    if (captureState.load (std::memory_order_acquire) == Requested
        && captureScratch.getNumSamples() == histLen && histLen > 0)
    {
        const int w = writeIndex;                       // oldest sample sits at the write position
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* h = history.getReadPointer (ch);
            float* s = captureScratch.getWritePointer (ch);
            FloatVectorOperations::copy (s,                 h + w, histLen - w);
            FloatVectorOperations::copy (s + (histLen - w), h,     w);
        }
        captureState.store (Ready, std::memory_order_release);
    }

    // ---- 2. write input into the circular history buffer ----
    if (recRaw->load() > 0.5f && histLen > 0 && numIn > 0 && numSamples <= histLen)
    {
        for (int ch = 0; ch < 2; ++ch)
        {
            const float* src = buffer.getReadPointer (jmin (ch, numIn - 1));
            float* dst = history.getWritePointer (ch);

            int pos = writeIndex, off = 0, remaining = numSamples;
            while (remaining > 0)
            {
                const int n = jmin (remaining, histLen - pos);
                FloatVectorOperations::copy (dst + pos, src + off, n);
                pos += n; off += n; remaining -= n;
                if (pos >= histLen) pos = 0;
            }
        }
        writeIndex = (writeIndex + numSamples) % histLen;
    }

    // ---- 3. riser playback, mixed on top of the (untouched) dry signal ----
    if (playing.load())
    {
        const SpinLock::ScopedTryLockType lock (audioLock);
        if (lock.isLocked())
        {
            if (audioRiser != nullptr)
            {
                const int len = audioRiser->getNumSamples();
                int pos = playPos.load();
                const int n = jmin (numSamples, len - pos);
                if (n > 0)
                    for (int ch = 0; ch < numOut; ++ch)
                        buffer.addFrom (ch, 0, *audioRiser, jmin (ch, 1), pos, n);
                pos += jmax (0, n);
                if (pos >= len) { playing.store (false); pos = 0; }
                playPos.store (pos);
            }
            else
                playing.store (false);
        }
    }
}

//==============================================================================
bool KeneVocalRiserAudioProcessor::requestCapture()
{
    if (! isRecordEnabled()) return false;
    int expected = Idle;
    return captureState.compare_exchange_strong (expected, Requested, std::memory_order_acq_rel);
}

bool KeneVocalRiserAudioProcessor::requestCaptureUi()
{
    const auto now = Time::getMillisecondCounter();
    if (now - lastUiRequestMs.load() < 250u) return false;      // OS key repeat / double click
    const bool ok = requestCapture();
    if (ok) lastUiRequestMs.store (now);
    return ok;
}

void KeneVocalRiserAudioProcessor::startPlayback()
{
    if (riserSamples.load() <= 0) return;
    playPos.store (0);
    playing.store (true);
}

void KeneVocalRiserAudioProcessor::stopPlayback() { playing.store (false); }

float KeneVocalRiserAudioProcessor::getPlaybackFraction() const
{
    if (! playing.load()) return 0.0f;
    return (float) playPos.load() / (float) jmax (1, riserSamples.load());
}

//==============================================================================
// MESSAGE THREAD
void KeneVocalRiserAudioProcessor::timerCallback()
{
    if (captureState.load (std::memory_order_acquire) == Ready)
        consumeCapture();

    // trigger parameter is momentary: once the audio thread has seen the edge, put it back to 0
    if (trigRaw->load() > 0.5f && triggerSeen.exchange (false))
    {
        auto* t = apvts.getParameter (kene::ids::trigger);
        t->beginChangeGesture();
        t->setValueNotifyingHost (0.0f);
        t->endChangeGesture();
    }

    // Re-render only once the settings have been stable for 120 ms: knob drags and tempo ramps
    // collapse into a single render instead of one render per tick.
    if (hasSource.load())
    {
        const auto cur = readParams();
        const auto now = Time::getMillisecondCounter();
        if (! (cur == lastSeen))
            { lastSeen = cur; lastChangeMs = now; }
        else if (! (cur == lastRequested) && now - lastChangeMs >= 120u)
            requestRender();
    }
}

KeneVocalRiserAudioProcessor::ParamSnapshot KeneVocalRiserAudioProcessor::readParams() const
{
    ParamSnapshot p;
    p.swell  = (int) std::lround (swellRaw->load());
    p.space  = spaceRaw->load();
    p.selLen = selLenRaw->load();
    p.selEnd = selEndRaw->load();
    p.norm   = normRaw->load() > 0.5f;
    p.bpm    = hostBpm.load();
    return p;
}

void KeneVocalRiserAudioProcessor::consumeCapture()
{
    std::vector<float> peaks;
    {
        const ScopedLock sl (sourceLock);
        const int len = captureScratch.getNumSamples();
        if (len > 0)
        {
            source.setSize (2, len, false, false, true);
            for (int ch = 0; ch < 2; ++ch)
                source.copyFrom (ch, 0, captureScratch, ch, 0, len);
            sourceRate = currentRate.load();
            hasSource.store (true);
            kene::computePeaks (source, 0, len, 512, peaks);
        }
    }
    captureState.store (Idle, std::memory_order_release);   // audio thread may capture again

    if (! peaks.empty())
    {
        {
            const ScopedLock ul (uiLock);
            displayData.inPeaks  = std::move (peaks);
            displayData.hasInput = true;
            displayVersion.store (displayVersion.load() + 1);
        }
        lastCaptureMs.store (Time::getMillisecondCounter());
        requestRender();
    }
}

void KeneVocalRiserAudioProcessor::requestRender()
{
    lastRequested = readParams();
    lastSeen      = lastRequested;
    renderPending.store (true);
    renderThread.notify();
}

void KeneVocalRiserAudioProcessor::renderLoop()
{
    ScopedNoDenormals noDenormals;                      // keep reverb tails from hitting slow denormal maths

    while (! renderThread.threadShouldExit())
    {
        renderThread.wait (-1);
        if (renderThread.threadShouldExit()) break;
        while (renderPending.exchange (false) && ! renderThread.threadShouldExit())
            renderOnce();
    }
}

void KeneVocalRiserAudioProcessor::renderOnce()
{
    const auto p = readParams();

    AudioBuffer<float> segment;
    double sr = 0.0;
    {
        const ScopedLock sl (sourceLock);
        if (! hasSource.load() || source.getNumSamples() <= 0) return;

        sr = sourceRate;
        const int total  = source.getNumSamples();
        const int endIdx = jlimit (1, total, total - (int) std::lround (p.selEnd * sr));
        const int want   = jmax (1, (int) std::lround (p.selLen * sr));
        const int start  = jmax (0, endIdx - want);
        const int len    = endIdx - start;
        if (len < 1) return;

        segment.setSize (2, len);
        for (int ch = 0; ch < 2; ++ch)
            segment.copyFrom (ch, 0, source, ch, start, len);
    }

    rendering.store (true);

    kene::RenderSettings rs;
    rs.sampleRate = sr;
    rs.bpm        = p.bpm;
    rs.swellIndex = p.swell;
    rs.space      = p.space / 100.0f;
    rs.normalize  = p.norm;

    auto out = std::make_unique<AudioBuffer<float>>();
    kene::renderRiser (segment, rs, *out);
    const int total = out->getNumSamples();

    std::vector<float> peaks;
    kene::computePeaks (*out, 0, total, 512, peaks);

    {
        const ScopedLock ul (uiLock);
        uiRiser.makeCopyOf (*out);
        uiRiserRate = sr;
        displayData.riserPeaks   = std::move (peaks);
        displayData.riserSeconds = (double) total / sr;
        displayVersion.store (displayVersion.load() + 1);
    }

    std::unique_ptr<AudioBuffer<float>> stale;
    {
        // Pointer swaps only - the audio thread is blocked for nanoseconds at most (and it never waits).
        const SpinLock::ScopedLockType sl (audioLock);
        if (playing.load() && playPos.load() > 0)
        {
            // Never splice a new riser into audio that is already playing: park it, the audio thread
            // switches to it as soon as playback is idle.
            stale.swap (pendingRiser);
            pendingRiser.swap (out);
            pendingFlag.store (true, std::memory_order_release);
        }
        else
        {
            stale.swap (pendingRiser);
            pendingFlag.store (false);
            audioRiser.swap (out);
            riserSamples.store (total);
        }
    }
    // 'stale' and 'out' (the replaced buffers) are freed here, on the render thread.

    rendering.store (false);
}

void KeneVocalRiserAudioProcessor::getDisplaySnapshot (DisplaySnapshot& out) const
{
    const ScopedLock sl (uiLock);
    out = displayData;
}

//==============================================================================
void KeneVocalRiserAudioProcessor::setSelection (float len, float end, bool asGesture)
{
    len = jlimit (kene::minSelection, (float) kene::historySeconds, len);
    end = jlimit (0.0f, (float) kene::historySeconds - len, end);

    auto* l = apvts.getParameter (kene::ids::sellen);
    auto* e = apvts.getParameter (kene::ids::selend);
    if (asGesture) { l->beginChangeGesture(); e->beginChangeGesture(); }
    l->setValueNotifyingHost (l->convertTo0to1 (len));
    e->setValueNotifyingHost (e->convertTo0to1 (end));
    if (asGesture) { l->endChangeGesture(); e->endChangeGesture(); }
}

void KeneVocalRiserAudioProcessor::beginSelectionGesture()
{
    apvts.getParameter (kene::ids::sellen)->beginChangeGesture();
    apvts.getParameter (kene::ids::selend)->beginChangeGesture();
}

void KeneVocalRiserAudioProcessor::endSelectionGesture()
{
    apvts.getParameter (kene::ids::sellen)->endChangeGesture();
    apvts.getParameter (kene::ids::selend)->endChangeGesture();
}

//==============================================================================
bool KeneVocalRiserAudioProcessor::exportWav (const File& file)
{
    AudioBuffer<float> copy;
    double sr = 44100.0;
    {
        const ScopedLock sl (uiLock);
        if (uiRiser.getNumSamples() <= 0) return false;
        copy.makeCopyOf (uiRiser);
        sr = uiRiserRate;
    }

    file.deleteFile();
    std::unique_ptr<FileOutputStream> os (file.createOutputStream());
    if (os == nullptr) return false;

    WavAudioFormat wav;
    std::unique_ptr<AudioFormatWriter> writer (wav.createWriterFor (os.get(), sr, 2, 24, {}, 0));
    if (writer == nullptr) return false;
    os.release();                                   // the writer owns the stream now

    return writer->writeFromAudioSampleBuffer (copy, 0, copy.getNumSamples());
}

File KeneVocalRiserAudioProcessor::createDragFile()
{
    if (! hasRiser()) return {};

    auto dir = File::getSpecialLocation (File::tempDirectory).getChildFile ("KENE Vocal Riser");
    dir.createDirectory();

    for (auto& f : dir.findChildFiles (File::findFiles, false, "*.wav"))      // tidy old temp files
        if (f.getLastModificationTime() < Time::getCurrentTime() - RelativeTime::hours (24.0))
            f.deleteFile();

    auto f = dir.getNonexistentChildFile ("KENE_Riser_" + Time::getCurrentTime().formatted ("%Y%m%d_%H%M%S"), ".wav", false);
    return exportWav (f) ? f : File();
}

//==============================================================================
void KeneVocalRiserAudioProcessor::getStateInformation (MemoryBlock& dest)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void KeneVocalRiserAudioProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (ValueTree::fromXml (*xml));
}

AudioProcessorEditor* KeneVocalRiserAudioProcessor::createEditor()
{
    return new KeneVocalRiserAudioProcessorEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new KeneVocalRiserAudioProcessor();
}
