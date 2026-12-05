#include "RiserEngine.h"
#include <cmath>
#include <algorithm>

namespace kene
{
double swellSeconds (int swellIndex, double bpm)
{
    static constexpr double bars[] = { 0.25, 0.5, 1.0, 2.0, 4.0 };
    swellIndex = juce::jlimit (0, 4, swellIndex);
    bpm        = juce::jlimit (20.0, 300.0, bpm);
    return (240.0 / bpm) * bars[swellIndex];          // one 4/4 bar = 240 / bpm seconds
}

void renderRiser (const juce::AudioBuffer<float>& segment,
                  const RenderSettings& rs,
                  juce::AudioBuffer<float>& out)
{
    const int n = segment.getNumSamples();
    jassert (n > 0 && segment.getNumChannels() >= 1);

    const int minTail = (int) std::lround (0.10 * rs.sampleRate);
    const int wanted  = (int) std::lround (swellSeconds (rs.swellIndex, rs.bpm) * rs.sampleRate);
    const int total   = std::max (wanted, n + minTail);

    out.setSize (2, total, false, true, false);        // render thread: allocation is fine here
    out.clear();

    for (int ch = 0; ch < 2; ++ch)
        out.copyFrom (ch, 0, segment, std::min (ch, segment.getNumChannels() - 1), 0, n);

    // ---- reverb over the whole buffer (tail rings out into the padded zeros) ----
    if (rs.space > 0.001f)
    {
        juce::Reverb reverb;
        reverb.setSampleRate (rs.sampleRate);

        juce::Reverb::Parameters p;
        p.roomSize   = 0.55f + 0.40f * rs.space;
        p.damping    = 0.35f;
        p.wetLevel   = 0.55f * rs.space;
        p.dryLevel   = 0.50f;
        p.width      = 1.0f;
        p.freezeMode = 0.0f;
        reverb.setParameters (p);

        reverb.processStereo (out.getWritePointer (0), out.getWritePointer (1), total);
    }

    // ---- reverse ----
    for (int ch = 0; ch < 2; ++ch)
        out.reverse (ch, 0, total);

    // ---- swell: rising gain curve over the entire riser ----
    for (int ch = 0; ch < 2; ++ch)
    {
        float* d = out.getWritePointer (ch);
        for (int i = 0; i < total; ++i)
        {
            const double t = (i + 0.5) / (double) total;
            d[i] *= (float) std::pow (t, 1.6);
        }
    }

    // ---- 2 ms edge fades (no clicks) ----
    const int fade = std::min (total / 2, (int) std::lround (0.002 * rs.sampleRate));
    for (int ch = 0; ch < 2; ++ch)
    {
        float* d = out.getWritePointer (ch);
        for (int i = 0; i < fade; ++i)
        {
            const float g = (float) i / (float) fade;
            d[i]             *= g;
            d[total - 1 - i] *= g;
        }
    }

    // ---- normalise to -1 dBFS ----
    if (rs.normalize)
    {
        const float peak = out.getMagnitude (0, total);
        if (peak > 1.0e-6f)
            out.applyGain (0.891f / peak);
    }
}

void computePeaks (const juce::AudioBuffer<float>& buffer, int start, int num,
                   int columns, std::vector<float>& peaks)
{
    peaks.assign ((size_t) columns, 0.0f);
    if (num <= 0 || columns <= 0) return;

    for (int c = 0; c < columns; ++c)
    {
        const int i0 = start + (int) ((int64_t) c       * num / columns);
        int       i1 = start + (int) ((int64_t) (c + 1) * num / columns);
        i1 = std::max (i1, i0 + 1);
        i1 = std::min (i1, start + num);

        float m = 0.0f;
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            m = std::max (m, buffer.getMagnitude (ch, i0, std::max (1, i1 - i0)));
        peaks[(size_t) c] = m;
    }
}
}
