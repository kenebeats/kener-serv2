#pragma once
#include "Common.h"

namespace kene
{
    // Length of the rolling input history that is grabbed when SPACE is pressed.
    constexpr double historySeconds    = 4.0;
    // The riser source is a window inside that history. Default = last 0.60 s.
    constexpr float  defaultSelection  = 0.60f;
    constexpr float  minSelection      = 0.05f;

    namespace ids
    {
        inline constexpr const char* swell     = "swell";
        inline constexpr const char* space     = "space";
        inline constexpr const char* rec       = "rec";
        inline constexpr const char* mode      = "mode";       // 0 = Manual, 1 = On Play
        inline constexpr const char* sellen    = "sellen";     // selection length  (s)
        inline constexpr const char* selend    = "selend";     // selection offset from the newest sample (s)
        inline constexpr const char* normalize = "normalize";
        inline constexpr const char* trigger   = "trigger";    // host-automatable capture trigger
    }

    inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        using namespace juce;
        AudioProcessorValueTreeState::ParameterLayout layout;

        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { ids::swell, 1 }, "Swell",
            StringArray { "1/4 bar", "1/2 bar", "1 bar", "2 bars", "4 bars" }, 2));

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::space, 1 }, "Space",
            NormalisableRange<float> (0.0f, 100.0f, 1.0f), 70.0f,
            AudioParameterFloatAttributes().withStringFromValueFunction (
                [] (float v, int) { return String (roundToInt (v)) + " %"; })));

        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::rec, 1 }, "Record", true));

        layout.add (std::make_unique<AudioParameterChoice> (
            ParameterID { ids::mode, 1 }, "Mode", StringArray { "Manual", "On Play" }, 0));

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::sellen, 1 }, "Selection Length",
            NormalisableRange<float> (minSelection, (float) historySeconds, 0.01f), defaultSelection,
            AudioParameterFloatAttributes().withStringFromValueFunction (
                [] (float v, int) { return String (v, 2) + " s"; })));

        layout.add (std::make_unique<AudioParameterFloat> (
            ParameterID { ids::selend, 1 }, "Selection Offset",
            NormalisableRange<float> (0.0f, (float) historySeconds - minSelection, 0.01f), 0.0f,
            AudioParameterFloatAttributes().withStringFromValueFunction (
                [] (float v, int) { return String (v, 2) + " s"; })));

        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::normalize, 1 }, "Normalize", true));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { ids::trigger, 1 },   "Capture Trigger", false));

        return layout;
    }
}
