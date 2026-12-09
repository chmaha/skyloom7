// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"

namespace skyloom
{
inline constexpr const char* kPluginName = "Skyloom 7";

namespace SkyID
{
    inline constexpr const char* input        = "input";
    inline constexpr const char* level        = "level";
    inline constexpr const char* duckMode     = "duckMode";
    inline constexpr const char* width        = "width";
    inline constexpr const char* loShelfFreq  = "loShelfFreq";
    inline constexpr const char* loShelfGain  = "loShelfGain";
    inline constexpr const char* hiShelfFreq  = "hiShelfFreq";
    inline constexpr const char* hiShelfGain  = "hiShelfGain";
    inline constexpr const char* gateAmount   = "gateAmount";
    inline constexpr const char* gateAttack   = "gateAttack";
    inline constexpr const char* gateRelease  = "gateRelease";
    inline constexpr const char* vlfLevel     = "vlfLevel";
    inline constexpr const char* vlfTime      = "vlfTime";
    inline constexpr const char* eqOn         = "meqOn";
    inline constexpr const char* eqLoCutOn    = "meqLoCutOn";
    inline constexpr const char* eqLoCutFreq  = "meqLoCutFreq";
    inline constexpr const char* eqLowOn      = "meqLowOn";
    inline constexpr const char* eqLowShelf   = "meqLowShelf";
    inline constexpr const char* eqLowFreq    = "meqLowFreq";
    inline constexpr const char* eqLowGain    = "meqLowGain";
    inline constexpr const char* eqLowQ       = "meqLowQ";
    inline constexpr const char* eqMidOn      = "meqMidOn";
    inline constexpr const char* eqMidFreq    = "meqMidFreq";
    inline constexpr const char* eqMidGain    = "meqMidGain";
    inline constexpr const char* eqMidQ       = "meqMidQ";
    inline constexpr const char* eqHighOn     = "meqHighOn";
    inline constexpr const char* eqHighShelf  = "meqHighShelf";
    inline constexpr const char* eqHighFreq   = "meqHighFreq";
    inline constexpr const char* eqHighGain   = "meqHighGain";
    inline constexpr const char* eqHighQ      = "meqHighQ";
    inline constexpr const char* eqHiCutOn    = "meqHiCutOn";
    inline constexpr const char* eqHiCutFreq  = "meqHiCutFreq";
}

namespace SurID
{
    inline constexpr const char* mode       = "surMode";
    inline constexpr const char* xfeed      = "surXfeed";
    inline constexpr const char* xdelay     = "surXDelay";
    inline constexpr const char* toCentre   = "surToCentre";
    inline constexpr const char* hardCentre = "surHardCentre";
    inline constexpr const char* flip       = "surFlip";
    inline constexpr const char* trim[6]  = { "surTrimFront", "surTrimCentre", "surTrimWide", "surTrimSide", "surTrimRear", "surTrimHeight" };
    inline constexpr const char* delay[6] = { "surDelayFront", "surDelayCentre", "surDelayWide", "surDelaySide", "surDelayRear", "surDelayHeight" };
    inline constexpr const char* width[6] = { "surWidthFront", "surWidthCentre", "surWidthWide", "surWidthSide", "surWidthRear", "surWidthHeight" };
}

inline bool isSurroundParameter (const juce::String& id) { return id.startsWith ("sur"); }

inline constexpr float kVlfOffDb = -36.0f;
inline constexpr float kXfeedOffDb = -30.0f;
inline constexpr float kTrimOffDb = -24.0f;

enum class InputMode { TrueStereo = 0, MonoToStereo, NoCrossfeed };
enum class DuckMode { Late = 0, Wet };

juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
concert7::ParamGroup groupOf (const juce::String& paramID);
bool isIRParameter (const juce::String& paramID);
}
