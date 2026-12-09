#pragma once

#include "HexGui.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

namespace ambience
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kArc = 2.35619449;
constexpr double kPbx = 24;
const char* const kVersion = SKYLOOM7_VERSION;
double clampd (double v, double a, double b) { return std::max (a, std::min (b, v)); }
std::string upper (std::string s)
{
    for (char& c : s) if (c >= 'a' && c <= 'z') c = (char) (c - 32);
    return s;
}

enum Fonts { fKnobBig = 1, fLabel, fValue, fCaps, fTick, fPill, fLcd, fBig, fSmall, fUi, fTab, fLcdSmall, fLcdTiny };

enum ItemKind { kKnob, kChoice, kToggle, kOption, kKeepMenu };
struct TabItem { int k; int kind; };
constexpr int kNumTabs = 10;
constexpr int kMaxItems = 12;
const TabItem kTabs[kNumTabs][kMaxItems] = {
    { { 10, kKnob }, { 9, kKnob }, { 23, kKnob }, { 43, kKnob }, { 39, kKnob }, { -1, 0 } },
    { { 20, kChoice }, { 3, kKnob }, { 4, kKnob }, { 5, kKnob }, { 6, kKnob }, { -1, 0 } },
    { { 24, kKnob }, { 25, kKnob }, { 35, kToggle }, { 36, kChoice }, { -1, 0 } },
    { { 27, kKnob }, { 26, kKnob }, { 28, kToggle }, { 29, kChoice }, { -1, 0 } },
    { { 11, kKnob }, { 12, kKnob }, { 13, kKnob }, { 14, kKnob }, { -1, 0 } },
    { { 31, kChoice }, { 32, kKnob }, { 33, kKnob }, { -1, 0 } },
    { { 17, kKnob }, { 18, kKnob }, { 19, kKnob }, { 44, kKnob }, { 45, kKnob }, { 46, kKnob }, { 81, kChoice }, { 34, kToggle }, { -1, 0 } },
    { { 69, kToggle }, { 70, kKnob }, { 71, kKnob }, { 72, kToggle }, { 73, kKnob }, { 74, kKnob }, { 75, kKnob },
      { 76, kKnob }, { 77, kKnob }, { 79, kKnob }, { 80, kKnob }, { -1, 0 } },
    { { 38, kChoice }, { 21, kKnob }, { 22, kKnob }, { GuiOptions::kLowCpu, kOption }, { GuiOptions::kHalfRate, kOption }, { 0, kKeepMenu }, { -1, 0 } },
    { { GuiSurround::kMode, kChoice }, { GuiSurround::kXfeed, kKnob }, { GuiSurround::kXdelay, kKnob }, { GuiSurround::kToCentre, kToggle },
      { GuiSurround::kHardCentre, kToggle }, { GuiSurround::kFlip, kToggle }, { -1, 0 } } };
constexpr int kSurTab = kNumTabs - 1;
constexpr int kEqTab = kNumTabs;
constexpr int kFirstTab = HexGui::kFlow ? 1 : 0;
const char* const kTabNames[kNumTabs] = { "REVERB", "DECAY", "EARLY", "ECHOES", "TONE", "MOTION", "DYNAMICS", "SPACE", "OPTIONS", "SURROUND" };
const char* const kThemeNames[7] = { "Auto", "Ember", "Violet", "Ocean", "Midnight", "Rose", "Copper" };
constexpr int kMeterBase = GuiMeters::kBase;
const char* const kKeepNames[] = { "Decay", "Pre-delay and offset", "Early / Late and VLF", "Mix and output", "Character",
                                   "Decay multipliers", "Echoes", "Motion and smoothing", "Gate and ducker", "Tone and Master EQ", "Space" };
constexpr int kNumKeep = 11;
const char* optionLabel (int o)
{
    switch (o) { case GuiOptions::kLowCpu: return "Low CPU"; case GuiOptions::kHalfRate: return "Half Rate"; default: return ""; }
}

const char* knobLabel (int k)
{
    switch (k)
    {
        case 0: return "Mix"; case 1: return "Level"; case 2: return "Decay Time"; case 3: return "Low Freq"; case 4: return "Low Mult";
        case 5: return "High Freq"; case 6: return "High Mult"; case 9: return "Width"; case 10: return "Pre-delay";
        case 11: return "Low Shelf"; case 12: return "Low Gain"; case 13: return "High Shelf"; case 14: return "High Gain";
        case 17: return "Gate"; case 18: return "Gate Attack"; case 19: return "Gate Release";
        case 20: return "Decay Mode"; case 21: return "Smooth"; case 22: return "IR Offset"; case 23: return "Pattern";
        case 24: return "Early Roll-off"; case 25: return "Late Roll-off"; case 26: return "Echo Time"; case 27: return "Echo Level";
        case 28: return "Echo Sync"; case 29: return "Echo Note"; case 31: return "Motion";
        case 32: return "Depth"; case 33: return "Rate"; case 34: return "Sidechain"; case 35: return "Pre-delay Sync";
        case 36: return "Pre-delay Note"; case 37: return "Early / Late"; case 38: return "Input"; case 39: return "Output";
        case 40: return "Early"; case 41: return "Late"; case 42: return "VLF Level"; case 43: return "VLF Time";
        case 44: return "Duck"; case 45: return "Threshold"; case 46: return "Duck Release";
        case 69: return "Hall Model"; case 70: return "Volume"; case 71: return "Absorption"; case 72: return "Place Source";
        case 73: return "Distance"; case 74: return "Source Size"; case 75: return "Mic Distance";
        case 76: return "Direct Highs"; case 77: return "Direct Air"; case 79: return "Direct Delay"; case 80: return "Reverb Gap";
        case 81: return "Duck Mode";
        case GuiSurround::kMode: return "Propagation"; case GuiSurround::kXfeed: return "Crossfeed";
        case GuiSurround::kXdelay: return "Crossfeed Delay"; case GuiSurround::kToCentre: return "Feed Centre";
        case GuiSurround::kHardCentre: return "Mono To Centre"; case GuiSurround::kFlip: return "Flip Side / Rear";
        default: return "";
    }
}

AmbienceGui::Rgb mixc (AmbienceGui::Rgb a, AmbienceGui::Rgb b, double t) { return { a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t }; }
AmbienceGui::Rgb mulc (AmbienceGui::Rgb a, double m) { return { std::min (1.0, a.r * m), std::min (1.0, a.g * m), std::min (1.0, a.b * m) }; }
double sstep (double t) { t = clampd (t, 0, 1); return t * t * (3 - 2 * t); }
double kind0 (double sgn, double s, double edge) { return sgn > 0 ? edge + (3.5 - edge) * s : 3.5 + (edge - 3.5) * s; }

constexpr int kDots = 25;
const char* const kRowNames[GuiSurround::kNumRows] = { "FRONT", "CENTRE", "WIDE", "SIDE", "REAR", "HEIGHT" };
const char* const kMeterViewNames[5] = { "Input Meters", "Output Meters", "Wet Mix Trim", "Wet Mix Delay", "Wet Mix Width" };
const char* const kMeterViewShort[5] = { "INPUT", "OUTPUT", "WET TRIM", "WET DELAY", "WET WIDTH" };
}
}

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
