#pragma once
#include "Common.h"
#include <vector>

// Offline (non-realtime) riser rendering. Only ever called from the render thread.
namespace kene
{
    struct RenderSettings
    {
        double sampleRate = 44100.0;
        double bpm        = 120.0;
        int    swellIndex = 2;        // 0..4 -> 1/4, 1/2, 1, 2, 4 bars
        float  space      = 0.7f;     // 0..1
        bool   normalize  = true;
    };

    // Total riser length requested by the Swell knob, in seconds.
    double swellSeconds (int swellIndex, double bpm);

    // segment : stereo excerpt of the captured audio (chronological order)
    // out     : resized to 2 x totalSamples and filled with the finished riser
    //
    // Algorithm (classic "reverse reverb" riser):
    //   1. place the excerpt at the start of a buffer as long as the swell length
    //   2. run a reverb over the whole buffer (the zero-padded part receives the tail)
    //   3. reverse the entire buffer -> the tail now swells up into the reversed vocal
    //   4. apply a rising gain curve over the full length (Swell)
    //   5. tiny edge fades, optional peak normalisation to -1 dBFS
    void renderRiser (const juce::AudioBuffer<float>& segment,
                      const RenderSettings& settings,
                      juce::AudioBuffer<float>& out);

    // Min/max-abs peaks for drawing. peaks is resized to 'columns'.
    void computePeaks (const juce::AudioBuffer<float>& buffer, int start, int num,
                       int columns, std::vector<float>& peaks);
}
