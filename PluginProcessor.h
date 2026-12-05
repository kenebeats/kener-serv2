#pragma once
#include "Common.h"
#include "Parameters.h"
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

class KeneVocalRiserAudioProcessor;

// Background worker that renders risers. All allocation happens here, never on the audio thread.
class RiserRenderThread : public juce::Thread
{
public:
    explicit RiserRenderThread (KeneVocalRiserAudioProcessor& o) : juce::Thread ("KENE riser render"), owner (o) {}
    void run() override;
private:
    KeneVocalRiserAudioProcessor& owner;
};

class KeneVocalRiserAudioProcessor : public juce::AudioProcessor,
                                     private juce::Timer
{
public:
    KeneVocalRiserAudioProcessor();
    ~KeneVocalRiserAudioProcessor() override;

    // ---- AudioProcessor ----
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    using juce::AudioProcessor::processBlock;       // keep the double-precision overload visible
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "KENE Vocal Riser"; }
    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- UI-facing API ----
    juce::AudioProcessorValueTreeState apvts;

    bool   requestCapture();                       // raw request. Safe from any thread.
    bool   requestCaptureUi();                     // same, but ignores OS key-repeat / double clicks (250 ms guard)
    void   startPlayback();
    void   stopPlayback();
    bool   isPlaying() const         { return playing.load(); }
    float  getPlaybackFraction() const;
    bool   hasRiser() const          { return riserSamples.load() > 0; }
    bool   isRendering() const       { return rendering.load(); }
    bool   isRecordEnabled() const   { return recRaw->load() > 0.5f; }
    double getBpm() const            { return hostBpm.load(); }
    juce::uint32 getLastCaptureMs() const { return lastCaptureMs.load(); }

    void setSelection (float lengthSec, float endOffsetSec, bool asGesture);
    void beginSelectionGesture();
    void endSelectionGesture();

    struct DisplaySnapshot
    {
        std::vector<float> inPeaks, riserPeaks;
        double riserSeconds = 0.0;
        bool   hasInput     = false;
    };
    juce::uint32 getDisplayVersion() const { return displayVersion.load(); }
    void getDisplaySnapshot (DisplaySnapshot& out) const;

    bool        exportWav (const juce::File& file);
    juce::File  createDragFile();                  // writes a temp WAV, returns it (or {} if no riser)

private:
    friend class RiserRenderThread;
    void timerCallback() override;

    struct ParamSnapshot
    {
        int swell = 2; float space = 70.0f, selLen = 0.6f, selEnd = 0.0f; bool norm = true; double bpm = 120.0;
        // tolerant comparison: parameters are quantised, tempo changes < 0.5 BPM are not worth a re-render
        bool operator== (const ParamSnapshot& o) const
        {
            return swell == o.swell && norm == o.norm
                && std::abs (space  - o.space)  < 1.0e-3f
                && std::abs (selLen - o.selLen) < 1.0e-3f
                && std::abs (selEnd - o.selEnd) < 1.0e-3f
                && std::abs (bpm - o.bpm) < 0.5;
        }
    };
    ParamSnapshot readParams() const;
    void consumeCapture();
    void requestRender();
    void renderLoop();
    void renderOnce();
    void clearAllAudio();

    // raw (atomic) parameter pointers - lock-free reads on any thread
    std::atomic<float>* swellRaw = nullptr; std::atomic<float>* spaceRaw = nullptr;
    std::atomic<float>* recRaw   = nullptr; std::atomic<float>* modeRaw  = nullptr;
    std::atomic<float>* selLenRaw = nullptr; std::atomic<float>* selEndRaw = nullptr;
    std::atomic<float>* normRaw  = nullptr; std::atomic<float>* trigRaw  = nullptr;

    // ---- audio-thread-only state ----
    juce::AudioBuffer<float> history;               // circular buffer, 2 ch
    int  writeIndex = 0;
    bool wasHostPlaying = false, wasTrigger = false;

    // ---- capture hand-off (audio thread -> message thread) ----
    enum CaptureState { Idle = 0, Requested = 1, Ready = 2 };
    std::atomic<int> captureState { Idle };
    juce::AudioBuffer<float> captureScratch;        // written by the audio thread only while state == Requested
    std::atomic<bool> triggerSeen { false };        // audio thread saw a rising edge on the trigger parameter
    std::atomic<juce::uint32> lastUiRequestMs { 0 };

    juce::CriticalSection sourceLock;               // never taken by the audio thread
    juce::AudioBuffer<float> source;                // last capture (full 4 s window)
    double sourceRate = 44100.0;
    std::atomic<bool> hasSource { false };

    // ---- riser hand-off (render thread -> audio thread) ----
    juce::SpinLock audioLock;                       // audio thread only try-locks; render thread holds it for a pointer swap
    std::unique_ptr<juce::AudioBuffer<float>> audioRiser;     // what the audio thread plays
    std::unique_ptr<juce::AudioBuffer<float>> pendingRiser;   // finished while the old one was still playing
    std::atomic<bool> pendingFlag { false };
    std::atomic<int>  riserSamples { 0 };
    std::atomic<bool> playing { false };
    std::atomic<int>  playPos { 0 };

    // ---- UI copy ----
    mutable juce::CriticalSection uiLock;
    DisplaySnapshot displayData;
    juce::AudioBuffer<float> uiRiser;
    double uiRiserRate = 44100.0;
    std::atomic<juce::uint32> displayVersion { 0 };

    std::atomic<double> hostBpm { 120.0 };
    std::atomic<double> currentRate { 44100.0 };
    std::atomic<juce::uint32> lastCaptureMs { 0 };
    std::atomic<bool> renderPending { false };
    std::atomic<bool> rendering { false };

    // message-thread only: debounce of re-renders
    ParamSnapshot lastRequested, lastSeen;
    juce::uint32 lastChangeMs = 0;

    RiserRenderThread renderThread;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeneVocalRiserAudioProcessor)
};
