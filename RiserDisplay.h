#pragma once
#include "Common.h"
#include "PluginProcessor.h"
#include "KeneUI.h"

// The black "screen": status, captured-input waveform with draggable selection,
// riser preview strip (hold to hear / drag out), selection length and BPM.
class RiserDisplay : public juce::Component
{
public:
    explicit RiserDisplay (KeneVocalRiserAudioProcessor& p);

    void paint (juce::Graphics&) override;
    void refresh();                                  // called by the editor timer

    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp   (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;

    static constexpr float designW = 1138.0f, designH = 475.0f;

private:
    enum class Drag { none, move, resizeLeft, resizeRight, riser };

    float scale() const { return (float) getWidth() / designW; }
    juce::Point<float> toDesign (const juce::MouseEvent& e) const { return e.position / scale(); }
    juce::String computeStatus (juce::Colour& dot) const;
    float selLen() const { return selLenRaw->load(); }
    float selEnd() const { return selEndRaw->load(); }

    KeneVocalRiserAudioProcessor& proc;
    std::atomic<float>* selLenRaw;
    std::atomic<float>* selEndRaw;

    KeneVocalRiserAudioProcessor::DisplaySnapshot snap;
    juce::uint32 lastVersion = (juce::uint32) -1;
    juce::String lastKey;

    Drag  dragMode = Drag::none;
    bool  gestureOpen = false, dragOutStarted = false, hoverRiser = false;
    float startLen = 0.0f, startEnd = 0.0f, startX = 0.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RiserDisplay)
};
