#pragma once
#include "Common.h"
#include "PluginProcessor.h"
#include "KeneUI.h"
#include "RiserDisplay.h"

class KeneVocalRiserAudioProcessorEditor : public juce::AudioProcessorEditor,
                                           private juce::Timer
{
public:
    explicit KeneVocalRiserAudioProcessorEditor (KeneVocalRiserAudioProcessor&);
    ~KeneVocalRiserAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;     // SPACE = capture
    void mouseEnter (const juce::MouseEvent&) override;  // grab focus so SPACE reaches us

private:
    void timerCallback() override;
    void updateModeButtons (float modeValue);
    void showOptionsMenu();
    void handleMenu (int result);
    void exportDialog();
    void updateEnabledStates();

    float uiScale() const { return (float) getWidth() / 1254.0f; }

    KeneVocalRiserAudioProcessor& proc;
    kene::KnobLookAndFeel lnf;

    RiserDisplay display;
    juce::Slider swellKnob, spaceKnob;
    kene::KeneButton recBtn, manualBtn, onPlayBtn, captureBtn, playBtn;
    kene::DragButton dragBtn;
    kene::KeneButton optionsBtn;

    juce::AudioProcessorValueTreeState::SliderAttachment swellAtt, spaceAtt;
    juce::ButtonParameterAttachment recAtt;
    juce::ParameterAttachment modeAtt;

    juce::String swellText, spaceText;
    bool lastHasRiser = false, lastRecOn = true, enabledInitialised = false;
    juce::TooltipWindow tooltipWindow { this, 700 };
    std::unique_ptr<juce::FileChooser> chooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (KeneVocalRiserAudioProcessorEditor)
};
