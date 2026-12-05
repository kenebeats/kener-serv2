// Headless functional tests for KENE Vocal Riser (Linux/GCC harness).
#include "Common.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#if JUCE_LINUX || JUCE_MAC
 #include <time.h>
#endif
#define private public
#define protected public
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "RiserEngine.h"
#undef private
#undef protected

// ---------- allocation tracking (counts only on threads that set g_track) ----------
static thread_local bool g_track = false;
static std::atomic<long> g_allocs { 0 };
void* operator new (std::size_t n)   { if (g_track) ++g_allocs; void* p = std::malloc (n ? n : 1); if (! p) throw std::bad_alloc(); return p; }
void* operator new[] (std::size_t n) { if (g_track) ++g_allocs; void* p = std::malloc (n ? n : 1); if (! p) throw std::bad_alloc(); return p; }
void operator delete (void* p) noexcept { if (g_track) ++g_allocs; std::free (p); }
void operator delete[] (void* p) noexcept { if (g_track) ++g_allocs; std::free (p); }
void operator delete (void* p, std::size_t) noexcept { if (g_track) ++g_allocs; std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { if (g_track) ++g_allocs; std::free (p); }

static int g_pass = 0, g_fail = 0;
#define CHECK(c, msg) do { if (c) { ++g_pass; std::printf ("  ok   %s\n", msg); } else { ++g_fail; std::printf ("  FAIL %s   (line %d)\n", msg, __LINE__); } } while (0)

using namespace juce;
static void pump (int ms) { MessageManager::getInstance()->runDispatchLoopUntil (ms); }
static double nowMs();
#if JUCE_LINUX || JUCE_MAC
static double threadCpuMs() { timespec t; clock_gettime (CLOCK_THREAD_CPUTIME_ID, &t); return (double) t.tv_sec * 1000.0 + (double) t.tv_nsec / 1.0e6; }
#else
static double threadCpuMs() { return nowMs(); }   // no portable per-thread CPU clock: falls back to wall time
#endif
static double nowMs() { return (double) Time::getHighResolutionTicks() * 1000.0 / (double) Time::getHighResolutionTicksPerSecond(); }
static float prm (KeneVocalRiserAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); }
static void setPrm (KeneVocalRiserAudioProcessor& p, const char* id, float plain)
{
    auto* q = p.apvts.getParameter (id);
    q->setValueNotifyingHost (q->convertTo0to1 (plain));
}

struct Rig
{
    KeneVocalRiserAudioProcessor p;
    double sr; int bs; AudioBuffer<float> buf; MidiBuffer midi; long long pos = 0;
    Rig (double s, int b) : sr (s), bs (b), buf (2, b) { p.setPlayConfigDetails (2, 2, sr, bs); p.prepareToPlay (sr, bs); }

    long block (const std::function<float (long long)>& gen, bool rightNeg = false)   // returns heap allocations seen inside processBlock
    {
        for (int i = 0; i < bs; ++i)
        {
            const float v = gen (pos + i);
            buf.setSample (0, i, v);
            buf.setSample (1, i, rightNeg ? -v : v);
        }
        const long before = g_allocs.load();
        g_track = true;
        p.processBlock (buf, midi);
        g_track = false;
        pos += bs;
        return g_allocs.load() - before;
    }
    bool waitRiser (int timeoutMs = 5000)
    {
        for (int t = 0; t < timeoutMs; t += 20)
        {
            pump (20);
            if (p.hasRiser() && ! p.isRendering() && ! p.renderPending.load())
            {
                pump (80);
                if (p.hasRiser() && ! p.isRendering() && ! p.renderPending.load()) return true;
            }
        }
        return false;
    }
    void captureTone()
    {
        auto tone = [] (long long n) { return 0.3f * std::sin ((float) n * 0.05f); };
        const int k = (int) (5.0 * sr / bs);
        for (int b = 0; b < k; ++b) block (tone);
        p.requestCapture();
        for (int b = 0; b < 3; ++b) block (tone);
    }
};

static const auto ramp = [] (long long n) { return (float) n * 1.0e-6f; };

//------------------------------------------------------------------------------
static void testCapture (double sr, int bs)
{
    std::printf ("\n[capture alignment / circular buffer] sr=%.0f block=%d\n", sr, bs);
    Rig r (sr, bs);
    const int kPress = (int) (5.0 * sr / bs);
    long long allocs = 0;
    for (int b = 0; b < kPress + 4; ++b)
    {
        if (b == kPress) CHECK (r.p.requestCapture(), "requestCapture accepted");
        allocs += r.block (ramp, true);
    }
    CHECK (allocs == 0, "no heap allocation/free on audio thread (idle + capture blocks)");
    pump (300);
    CHECK (r.p.hasSource.load(), "capture consumed by message-thread timer");

    ScopedLock sl (r.p.sourceLock);
    const int L = r.p.source.getNumSamples();
    CHECK (L == (int) std::ceil (4.0 * sr) + 1, "capture window = 4.0 s");
    const long long lastIdx  = std::llround (r.p.source.getSample (0, L - 1) * 1.0e6);
    const long long pressIdx = (long long) kPress * bs;   // first sample of the block that was running when the request was made
    std::printf ("  newest captured sample = %lld ; last sample before the key press = %lld  (diff %+lld = %+.1f ms)\n",
                 lastIdx, pressIdx - 1, lastIdx - (pressIdx - 1), (double) (lastIdx - (pressIdx - 1)) * 1000.0 / sr);
    CHECK (lastIdx <= pressIdx - 1, "capture contains NO audio recorded after the key press");
    CHECK (lastIdx >= pressIdx - 1, "capture contains ALL audio up to the key press");

    bool contiguous = true, stereoOk = true;
    for (int i = L - 60000; i < L - 1; ++i)
    {
        const float a = r.p.source.getSample (0, i), b = r.p.source.getSample (0, i + 1);
        if (std::abs ((b - a) - 1.0e-6f) > 2.0e-7f) { contiguous = false; break; }
        if (std::abs (r.p.source.getSample (1, i) + a) > 1.0e-9f) { stereoOk = false; break; }
    }
    CHECK (contiguous, "captured window contiguous across ring-buffer wrap (no gaps/duplicates)");
    CHECK (stereoOk, "left/right captured aligned");
}

static void testRender (double sr)
{
    std::printf ("\n[reverse / swell / space render] sr=%.0f\n", sr);
    const int n = (int) (0.6 * sr);
    AudioBuffer<float> seg (2, n);
    for (int i = 0; i < n; ++i)
    {
        const float env = std::sin (MathConstants<float>::pi * (float) i / (float) n);
        const float v = 0.5f * env * std::sin (MathConstants<float>::twoPi * 440.0f * (float) i / (float) sr);
        seg.setSample (0, i, v); seg.setSample (1, i, v * 0.5f);
    }

    kene::RenderSettings rs; rs.sampleRate = sr; rs.bpm = 120.0; rs.swellIndex = 2; rs.space = 0.0f; rs.normalize = false;
    AudioBuffer<float> out;
    kene::renderRiser (seg, rs, out);
    const int total = out.getNumSamples();
    CHECK (total == (int) std::lround (2.0 * sr), "Swell '1 bar' @120 BPM = 2.000 s");

    bool finite = true;
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < total; ++i) if (! std::isfinite (out.getSample (ch, i))) finite = false;
    CHECK (finite, "no NaN/Inf");

    double worst = 0.0; int checked = 0;
    const int fade = (int) std::lround (0.002 * sr);
    for (int i = fade; i < n - fade; ++i)
    {
        const int j = total - 1 - i;
        const float s = seg.getSample (0, i);
        if (std::abs (s) < 0.05f) continue;
        const double expected = s * std::pow ((j + 0.5) / total, 1.6);
        worst = std::max (worst, std::abs (out.getSample (0, j) - expected) / std::abs (expected));
        ++checked;
    }
    std::printf ("  reverse+swell: %d samples compared, worst relative error %.2e\n", checked, worst);
    CHECK (checked > 1000 && worst < 1.0e-3, "Space 0%: output == reversed excerpt x rising t^1.6 curve");
    CHECK (std::abs (out.getSample (0, 0)) < 1.0e-6f, "riser starts from silence");
    std::printf ("  Space 0%%: pre-roll region before the reversed vocal peak = %.2e (silent)\n", out.getMagnitude (0, 0, total - n - 10));

    rs.space = 0.7f; rs.normalize = true;
    kene::renderRiser (seg, rs, out);
    CHECK (std::abs (out.getMagnitude (0, total) - 0.891f) < 0.002f, "normalize -> peak = -1 dBFS");
    const float tailPeak = out.getMagnitude (0, total / 20, (total - n) - total / 20);
    std::printf ("  Space 70%%: reverse-reverb build-up before the vocal, peak = %.3f\n", tailPeak);
    CHECK (tailPeak > 0.02f, "Space 70%: reverse-reverb tail audible before the vocal hits");
    auto rms = [&] (int a, int b) { double s = 0; for (int i = a; i < b; ++i) s += out.getSample (0, i) * out.getSample (0, i); return std::sqrt (s / (b - a)); };
    CHECK (rms (total - n, total) > 3.0 * rms (0, total / 8), "level rises toward the end");

    const double bars[] = { 0.25, 0.5, 1, 2, 4 };
    bool lensOk = true;
    for (int s = 0; s < 5; ++s)
    {
        rs.swellIndex = s; kene::renderRiser (seg, rs, out);
        const int want = std::max ((int) std::lround (240.0 / 120.0 * bars[s] * sr), n + (int) std::lround (0.1 * sr));
        if (out.getNumSamples() != want) lensOk = false;
    }
    CHECK (lensOk, "all five Swell steps give the expected length");

    rs.swellIndex = 4; rs.space = 1.0f;
    const double t0 = nowMs(); kene::renderRiser (seg, rs, out); const double t1 = nowMs();
    std::printf ("  render time, 4 bars (8 s), Space 100%%: %.1f ms (render thread, not audio thread)\n", t1 - t0);
}

static void testPlaybackAndExport (double sr, int bs)
{
    std::printf ("\n[preview playback / WAV export / drag file] sr=%.0f block=%d\n", sr, bs);
    Rig r (sr, bs);
    CHECK (! [&] { r.p.startPlayback(); return r.p.isPlaying(); }(), "PLAY with no riser does nothing (no crash)");
    r.captureTone();
    CHECK (r.waitRiser(), "riser rendered in background after capture");

    AudioBuffer<float> riser;
    { ScopedLock ul (r.p.uiLock); riser.makeCopyOf (r.p.uiRiser); }
    const int len = riser.getNumSamples();
    CHECK (len > 0, "riser available for UI/export");

    r.block ([] (long long) { return 0.1f; });
    CHECK (std::abs (r.buf.getSample (0, 10) - 0.1f) < 1.0e-7f, "dry input passes through untouched when not playing");

    r.p.startPlayback();
    CHECK (r.p.isPlaying(), "startPlayback arms playback");
    long long allocs = 0; int pos = 0; double worst = 0.0; bool ended = false;
    for (int b = 0; b < len / bs + 6 && ! ended; ++b)
    {
        allocs += r.block ([] (long long) { return 0.1f; });
        for (int i = 0; i < bs; ++i)
        {
            const int idx = pos + i;
            for (int ch = 0; ch < 2; ++ch)
            {
                const float expected = 0.1f + (idx < len ? riser.getSample (ch, idx) : 0.0f);
                worst = std::max (worst, (double) std::abs (r.buf.getSample (ch, i) - expected));
            }
        }
        pos += bs;
        ended = ! r.p.isPlaying();
    }
    std::printf ("  playback: %d samples, worst deviation from (dry + riser) = %.2e\n", len, worst);
    CHECK (ended, "playback stops by itself at the end of the riser");
    CHECK (worst < 1.0e-6, "output == dry + riser sample-exact (no dropouts/clicks from the player)");
    CHECK (allocs == 0, "no allocation on audio thread during playback");
    CHECK (r.p.playPos.load() == 0, "play position reset after the end");

    auto f = File::getSpecialLocation (File::tempDirectory).getChildFile ("kene_test_export.wav");
    CHECK (r.p.exportWav (f), "exportWav succeeds");
    AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> rd (fm.createReaderFor (f));
    CHECK (rd != nullptr, "exported file is a readable audio file");
    if (rd != nullptr)
    {
        CHECK (rd->numChannels == 2 && rd->bitsPerSample == 24 && rd->sampleRate == sr, "WAV: 2 ch / 24 bit / correct sample rate");
        CHECK ((int) rd->lengthInSamples == len, "WAV length == riser length");
        AudioBuffer<float> back (2, len);
        rd->read (&back, 0, len, 0, true, true);
        double e = 0; for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < len; ++i) e = std::max (e, (double) std::abs (back.getSample (ch, i) - riser.getSample (ch, i)));
        std::printf ("  WAV round-trip max error %.2e (24-bit LSB = 1.2e-7)\n", e);
        CHECK (e < 2.0e-7, "WAV content identical to the riser (24-bit precision)");
    }
    rd.reset();
    CHECK (r.p.exportWav (f), "exporting over an existing file works");
    rd.reset (fm.createReaderFor (f));
    CHECK (rd != nullptr && (int) rd->lengthInSamples == len, "overwrite does not append");
    rd.reset();
    auto d = r.p.createDragFile();
    CHECK (d.existsAsFile() && d.getFileExtension() == ".wav", "drag-out temp WAV created");
    f.deleteFile(); d.deleteFile();
}

struct FakeHead : AudioPlayHead
{
    bool playing = false; double bpm = 120.0;
    Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setIsPlaying (playing); i.setBpm (bpm); return i; }
};

static void testHost (double sr, int bs)
{
    std::printf ("\n[host integration: ON PLAY, tempo, trigger parameter] sr=%.0f block=%d\n", sr, bs);
    Rig r (sr, bs);
    FakeHead head; r.p.setPlayHead (&head);
    r.captureTone();
    CHECK (r.waitRiser(), "riser ready");
    auto idle = [] (long long) { return 0.0f; };

    setPrm (r.p, kene::ids::mode, 1.0f);                 // ON PLAY
    head.playing = false; r.block (idle);
    CHECK (! r.p.isPlaying(), "ON PLAY: idle transport does not fire");
    head.playing = true;  r.block (idle);
    CHECK (r.p.isPlaying(), "ON PLAY: riser fires when the host transport starts");

    r.p.stopPlayback(); setPrm (r.p, kene::ids::mode, 0.0f);   // MANUAL
    head.playing = false; r.block (idle); head.playing = true; r.block (idle);
    CHECK (! r.p.isPlaying(), "MANUAL: transport start does NOT fire");

    head.bpm = 100.0; r.block (idle);
    CHECK (std::abs (r.p.getBpm() - 100.0) < 1.0e-9, "host BPM read");
    pump (400);                                          // 120 ms debounce + render
    CHECK (r.waitRiser(), "re-rendered after tempo change");
    int len; { ScopedLock ul (r.p.uiLock); len = r.p.uiRiser.getNumSamples(); }
    std::printf ("  riser length @100 BPM = %.3f s (expected 2.400)\n", (double) len / sr);
    CHECK (std::abs ((double) len / sr - 2.4) < 0.01, "Swell follows host tempo");

    // tempo drift (automation ramp): count renders
    const auto v0 = r.p.getDisplayVersion();
    for (int i = 0; i < 25; ++i) { head.bpm = 100.0 + 0.3 * i; r.block (idle); pump (40); }
    pump (600);
    const auto renders = r.p.getDisplayVersion() - v0;
    std::printf ("  25 small tempo steps over 1 s caused %u re-renders\n", (unsigned) renders);
    CHECK (renders <= 4, "tempo automation does not trigger a render storm");

    // NaN / zero tempo from a misbehaving host
    head.bpm = 0.0; r.block (idle); pump (200);
    head.bpm = std::nan (""); r.block (idle);
    const auto v1 = r.p.getDisplayVersion(); pump (500);
    CHECK (r.p.getDisplayVersion() - v1 <= 1, "NaN tempo from host does not cause endless re-rendering");
    head.bpm = 120.0; r.block (idle);

    // capture trigger parameter
    r.p.hasSource.store (false);
    setPrm (r.p, kene::ids::trigger, 1.0f);
    r.block (idle);
    pump (300);
    CHECK (r.p.hasSource.load(), "Capture Trigger parameter (rising edge) captures");
    std::printf ("  trigger parameter value after capture = %.0f\n", prm (r.p, kene::ids::trigger));
    CHECK (prm (r.p, kene::ids::trigger) < 0.5f, "trigger is momentary (returns to 0 so the next press works)");

    // REC off disables capture
    setPrm (r.p, kene::ids::rec, 0.0f);
    CHECK (! r.p.requestCapture(), "REC off: capture refused");
}

static void testStress()
{
    std::printf ("\n[thread-safety stress: 3 s of audio thread vs. UI/param/capture/playback churn]\n");
    Rig r (48000.0, 512);
    r.captureTone(); r.waitRiser();
    std::atomic<bool> stop { false };
    std::atomic<long> blocks { 0 }, bad { 0 }, tracked { 0 };
    std::atomic<double> maxMs { 0.0 }, maxCpuMs { 0.0 };
    std::thread audio ([&]
    {
        AudioBuffer<float> b (2, 512); MidiBuffer m; Random rnd (7);
        g_track = true;
        const long before = g_allocs.load();
        while (! stop.load())
        {
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) b.setSample (ch, i, rnd.nextFloat() * 0.6f - 0.3f);
            const double t0 = nowMs(), c0 = threadCpuMs();
            r.p.processBlock (b, m);
            const double dt = nowMs() - t0, dc = threadCpuMs() - c0;
            if (dt > maxMs.load()) maxMs.store (dt);
            if (dc > maxCpuMs.load()) maxCpuMs.store (dc);
            for (int i = 0; i < 512; ++i) { const float v = b.getSample (0, i); if (! std::isfinite (v) || std::abs (v) > 5.0f) { ++bad; break; } }
            ++blocks;
            std::this_thread::sleep_for (std::chrono::microseconds (300));
        }
        tracked = g_allocs.load() - before;
        g_track = false;
    });

    Random rnd (3);
    const double end = nowMs() + 3000.0;
    int it = 0;
    while (nowMs() < end)
    {
        ++it;
        if (it % 7 == 0)  r.p.requestCapture();
        if (it % 5 == 0)  setPrm (r.p, kene::ids::swell, (float) rnd.nextInt (5));
        if (it % 3 == 0)  setPrm (r.p, kene::ids::space, rnd.nextFloat() * 100.0f);
        if (it % 11 == 0) r.p.startPlayback();
        if (it % 13 == 0) r.p.stopPlayback();
        if (it % 4 == 0)  r.p.setSelection (0.05f + rnd.nextFloat() * 3.9f, rnd.nextFloat() * 3.9f, false);
        if (it % 17 == 0) setPrm (r.p, kene::ids::rec, rnd.nextBool() ? 1.0f : 0.0f);
        if (it % 9 == 0)  r.p.hostBpm.store (60.0 + rnd.nextFloat() * 120.0);
        if (it % 19 == 0) r.p.exportWav (File::getSpecialLocation (File::tempDirectory).getChildFile ("kene_stress.wav"));
        pump (8);
    }
    stop = true; audio.join();
    std::printf ("  audio blocks: %ld, UI iterations: %d, slowest processBlock: %.3f ms wall / %.3f ms CPU (budget at 48k/512 = 10.667 ms; single-core box, wall time includes OS preemption)\n", blocks.load(), it, maxMs.load(), maxCpuMs.load());
    CHECK (bad.load() == 0, "output always finite and bounded during churn");
    CHECK (tracked.load() == 0, "ZERO heap allocations/frees on audio thread during churn");
    CHECK (maxCpuMs.load() < 1.0, "worst-case processBlock CPU time < 1 ms (Debug build)");
    CHECK (maxMs.load() < 10.0, "worst-case processBlock wall time inside the 10.7 ms block budget");
    File (File::getSpecialLocation (File::tempDirectory).getChildFile ("kene_stress.wav")).deleteFile();
}

static void testCpu()
{
    std::printf ("\n[CPU cost of processBlock, 48 kHz / 512]\n");
    Rig r (48000.0, 512);
    r.captureTone(); r.waitRiser();
    Random rnd (1);
    for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i) r.buf.setSample (ch, i, rnd.nextFloat() - 0.5f);
    MidiBuffer m;
    for (int i = 0; i < 200; ++i) r.p.processBlock (r.buf, m);
    double tot = 0, mx = 0;
    const int N = 4000;
    for (int i = 0; i < N; ++i) { const double t = nowMs(); r.p.processBlock (r.buf, m); const double d = nowMs() - t; tot += d; mx = std::max (mx, d); }
    const double budget = 512.0 / 48000.0 * 1000.0;
    std::printf ("  idle (recording only): avg %.1f us, max %.1f us  -> %.3f %% of block budget\n", tot / N * 1000.0, mx * 1000.0, tot / N / budget * 100.0);
    r.p.requestCapture();
    const double t = nowMs(); r.p.processBlock (r.buf, m); const double cap = nowMs() - t;
    std::printf ("  block that performs the 4 s capture copy: %.1f us (%.2f %% of budget)\n", cap * 1000.0, cap / budget * 100.0);
    r.p.startPlayback();
    tot = 0; mx = 0;
    for (int i = 0; i < 300; ++i) { r.p.startPlayback(); const double t2 = nowMs(); r.p.processBlock (r.buf, m); const double d = nowMs() - t2; tot += d; mx = std::max (mx, d); }
    std::printf ("  while playing the riser: avg %.1f us, max %.1f us\n", tot / 300 * 1000.0, mx * 1000.0);
    CHECK (tot / N / budget < 0.02, "idle CPU < 2 % of one core's block budget");
}


static void testSplice (double sr, int bs)
{
    std::printf ("\n[re-render while the riser is playing]\n");
    Rig r (sr, bs);
    r.captureTone();
    r.waitRiser();
    AudioBuffer<float> oldRiser; { ScopedLock ul (r.p.uiLock); oldRiser.makeCopyOf (r.p.uiRiser); }
    const int len = oldRiser.getNumSamples();
    auto silence = [] (long long) { return 0.0f; };
    r.p.startPlayback();
    int pos = 0; double worst = 0; bool changed = false;
    for (int b = 0; b < len / bs + 8; ++b)
    {
        if (b == 20 && ! changed) { setPrm (r.p, kene::ids::swell, 4.0f); setPrm (r.p, kene::ids::space, 20.0f); changed = true; pump (700); }
        r.block (silence);
        for (int i = 0; i < bs; ++i)
        {
            const int idx = pos + i;
            const float expected = idx < len ? oldRiser.getSample (0, idx) : 0.0f;
            worst = std::max (worst, (double) std::abs (r.buf.getSample (0, i) - expected));
        }
        pos += bs;
        if (! r.p.isPlaying()) break;
    }
    std::printf ("  worst deviation from the riser that was playing when Swell/Space changed: %.3e\n", worst);
    CHECK (worst < 1.0e-6, "audio already playing is never spliced with a freshly rendered riser");
    AudioBuffer<float> newRiser; { ScopedLock ul (r.p.uiLock); newRiser.makeCopyOf (r.p.uiRiser); }
    CHECK (newRiser.getNumSamples() != len, "new settings produced a different riser");
    r.p.startPlayback();
    r.block (silence);
    double w2 = 0; for (int i = 0; i < bs; ++i) w2 = std::max (w2, (double) std::abs (r.buf.getSample (0, i) - newRiser.getSample (0, i)));
    CHECK (w2 < 1.0e-6, "next PLAY uses the new riser");
}

static void testState()
{
    std::printf ("\n[state save / restore + selection clamping]\n");
    Rig a (48000.0, 512);
    setPrm (a.p, kene::ids::swell, 3.0f); setPrm (a.p, kene::ids::space, 33.0f);
    a.p.setSelection (1.25f, 0.5f, false);
    MemoryBlock mb; a.p.getStateInformation (mb);
    Rig b (48000.0, 512);
    b.p.setStateInformation (mb.getData(), (int) mb.getSize());
    CHECK ((int) prm (b.p, kene::ids::swell) == 3 && std::abs (prm (b.p, kene::ids::space) - 33.0f) < 0.01f, "Swell/Space restored");
    CHECK (std::abs (prm (b.p, kene::ids::sellen) - 1.25f) < 0.011f && std::abs (prm (b.p, kene::ids::selend) - 0.5f) < 0.011f, "selection restored");
    a.p.setSelection (10.0f, 10.0f, false);
    CHECK (prm (a.p, kene::ids::sellen) <= 4.001f && prm (a.p, kene::ids::sellen) + prm (a.p, kene::ids::selend) <= 4.011f, "selection clamped inside the 4 s window");
    CHECK (std::abs (prm (b.p, kene::ids::sellen) - 1.25f) < 0.011f, "default selection param exists");
    Rig c (48000.0, 512);
    CHECK (std::abs (prm (c.p, kene::ids::sellen) - 0.60f) < 0.011f, "default capture length is 0.60 s");
}

static void testEditor()
{
    std::printf ("\n[editor: construction, buttons, knobs, SPACE key, snapshot]\n");
    Rig r (48000.0, 512);
    auto speech = [] (long long n)
    {
        const double t = (double) n / 48000.0, ph = std::fmod (t, 0.9);
        const double env = ph < 0.55 ? std::sin (3.14159265 * ph / 0.55) : 0.0;
        return (float) (0.55 * env * std::sin (6.2831853 * (180.0 + 60.0 * std::sin (t * 7.0)) * t) + 0.08 * env * std::sin (6.2831853 * 1900.0 * t));
    };
    const int k = (int) (5.0 * 48000.0 / 512);
    for (int b = 0; b < k; ++b) r.block (speech);

    std::unique_ptr<AudioProcessorEditor> base (r.p.createEditor());
    auto* ed = dynamic_cast<KeneVocalRiserAudioProcessorEditor*> (base.get());
    CHECK (ed != nullptr, "editor constructs");
    if (ed == nullptr) return;
    CHECK (ed->getWidth() == 760 && ed->getHeight() == 760, "default size 760x760");
    CHECK (ed->getConstrainer() != nullptr, "resize constrainer present (host-resizable, fixed aspect)");

    ed->display.refresh(); pump (120);
    CHECK (! ed->playBtn.isEnabled() && ! ed->dragBtn.isEnabled(), "PLAY and DRAG look disabled while there is no riser (nothing to play/export)");
    CHECK (ed->captureBtn.isEnabled(), "CAPTURE enabled while REC is on");

    CHECK (ed->keyPressed (KeyPress (KeyPress::spaceKey)), "SPACE key handled by editor");
    for (int b = 0; b < 3; ++b) r.block (speech);
    pump (300);
    CHECK (r.p.hasSource.load(), "SPACE -> capture arrived");
    CHECK (r.waitRiser(), "SPACE -> riser generated");

    // held SPACE (OS key-repeat): a second press ~100 ms after a completed capture must not capture again
    r.waitRiser(); pump (350);
    ed->keyPressed (KeyPress (KeyPress::spaceKey));
    for (int b = 0; b < 2; ++b) r.block (speech);
    pump (100);                                         // capture consumed -> state back to Idle
    ed->keyPressed (KeyPress (KeyPress::spaceKey));     // OS auto-repeat
    CHECK (r.p.captureState.load() == 0, "key-repeat within 250 ms of a capture is ignored");
    pump (350);
    ed->captureBtn.triggerClick(); pump (120);
    CHECK (r.p.captureState.load() != 0, "CAPTURE button requests a capture");
    for (int b = 0; b < 3; ++b) r.block (speech);
    pump (300);

    ed->recBtn.triggerClick(); pump (120);
    CHECK (prm (r.p, kene::ids::rec) < 0.5f, "REC button toggles the rec parameter off");
    ed->recBtn.triggerClick(); pump (120);
    CHECK (prm (r.p, kene::ids::rec) > 0.5f, "REC button toggles it back on");

    ed->onPlayBtn.triggerClick(); pump (150);
    CHECK (prm (r.p, kene::ids::mode) > 0.5f && ed->onPlayBtn.getToggleState() && ! ed->manualBtn.getToggleState(), "ON PLAY selects mode, MANUAL deselects");
    ed->manualBtn.triggerClick(); pump (150);
    CHECK (prm (r.p, kene::ids::mode) < 0.5f && ed->manualBtn.getToggleState() && ! ed->onPlayBtn.getToggleState(), "MANUAL selects mode, ON PLAY deselects");

    CHECK (r.waitRiser(), "riser present for PLAY test");
    ed->playBtn.triggerClick(); pump (120);
    CHECK (r.p.isPlaying(), "PLAY button starts playback");
    ed->playBtn.triggerClick(); pump (120);
    CHECK (! r.p.isPlaying(), "PLAY button stops playback");

    ed->swellKnob.setValue (4.0, sendNotificationSync); ed->spaceKnob.setValue (25.0, sendNotificationSync); pump (60);
    CHECK ((int) prm (r.p, kene::ids::swell) == 4 && std::abs (prm (r.p, kene::ids::space) - 25.0f) < 0.01f, "knobs drive parameters");
    CHECK (ed->swellText == "4 bars" && ed->spaceText == "25 %", "knob value labels update");

    ed->handleMenu (101);
    CHECK (std::abs (prm (r.p, kene::ids::sellen) - 0.60f) < 0.011f, "OPTIONS: selection preset 0.60 s");
    ed->handleMenu (104);
    CHECK (std::abs (prm (r.p, kene::ids::sellen) - 4.0f) < 0.011f, "OPTIONS: selection preset 4.00 s");
    const float n0 = prm (r.p, kene::ids::normalize);
    ed->handleMenu (2);
    CHECK ((prm (r.p, kene::ids::normalize) > 0.5f) != (n0 > 0.5f), "OPTIONS: normalize toggles");
    ed->handleMenu (2);
    ed->handleMenu (101);
    ed->swellKnob.setValue (2.0, sendNotificationSync); ed->spaceKnob.setValue (70.0, sendNotificationSync);
    r.waitRiser(); pump (200);

    ed->display.refresh();
    ed->setSize (760, 760);
    Image img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    File png (SystemStats::getEnvironmentVariable ("KENE_SNAPSHOT", File::getSpecialLocation (File::tempDirectory).getChildFile ("kene_editor.png").getFullPathName()));
    png.deleteFile();
    PNGImageFormat fmt;
    if (auto os = png.createOutputStream()) fmt.writeImageToStream (img, *os);
    std::printf ("  snapshot written: %s (%dx%d)\n", png.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
    base.reset();
}

int main()
{
    ScopedJuceInitialiser_GUI init;
    {
        auto names = Font::findAllTypefaceNames();
        std::printf ("system typefaces visible to JUCE: %d ; default sans = '%s' ; Bahnschrift present: %d\n",
                     names.size(), Font::getDefaultSansSerifFontName().toRawUTF8(), (int) names.contains ("Bahnschrift"));
        for (int i = 0; i < jmin (5, names.size()); ++i) std::printf ("   %s\n", names[i].toRawUTF8());
    }
    testCapture (48000.0, 512);
    testCapture (44100.0, 480);
    testCapture (96000.0, 64);
    testRender (48000.0);
    testPlaybackAndExport (48000.0, 512);
    testHost (48000.0, 512);
    testSplice (48000.0, 512);
    testState();
    testCpu();
    testStress();
    testEditor();
    std::printf ("\n==== %d checks passed, %d FAILED ====\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
