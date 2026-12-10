// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later
// Parameter helpers and the Concert7 controls adapted from Concert7 (Philip Schopen, GPL-3.0-or-later)

#include "Params.h"
#include "dsp/Distance.h"
#include "skyloom/Surround.h"
#include <map>

namespace skyloom
{
using namespace juce;
using namespace concert7;

namespace
{
    struct TypedValue
    {
        bool ok = false;
        double number = 0.0;
        String unit;
        bool is (const char* u) const { return unit == u; }
        bool kilo() const { return unit.startsWithChar ('k'); }
    };

    TypedValue parseTyped (const String& text)
    {
        TypedValue t;
        auto s = text.toLowerCase().removeCharacters (" \t'").replaceCharacter (',', '.');
        int i = 0;
        if (s[0] == '+' || s[0] == '-') ++i;
        const int digitsStart = i;
        while (CharacterFunctions::isDigit (s[i]) || s[i] == '.') ++i;
        if (i == digitsStart) return t;
        t.ok = true;
        t.number = s.substring (0, i).getDoubleValue();
        t.unit = s.substring (i);
        return t;
    }

    bool isOffText (const String& text)
    {
        const auto s = text.trim().toLowerCase();
        return s == "off" || s == "-inf" || s == "inf";
    }

    float parseMs (const String& text)
    {
        const auto t = parseTyped (text);
        return (float) (t.is ("s") || t.is ("sec") ? t.number * 1000.0 : t.number);
    }

    float parseSeconds (const String& text)
    {
        const auto t = parseTyped (text);
        return (float) (t.is ("ms") ? t.number / 1000.0 : t.number);
    }

    float parseHz (const String& text)
    {
        const auto t = parseTyped (text);
        return (float) (t.kilo() ? t.number * 1000.0 : t.number);
    }

    float parseNumber (const String& text) { return (float) parseTyped (text).number; }

    float clampToRange (const NormalisableRange<float>& r, float v)
    {
        return std::isfinite (v) ? r.snapToLegalValue (jlimit (r.start, r.end, v)) : r.start;
    }

    NormalisableRange<float> logRange (float lo, float hi)
    {
        return NormalisableRange<float> (lo, hi,
            [] (float start, float end, float v) { return start * std::pow (end / start, v); },
            [] (float start, float end, float v) { return std::log (v / start) / std::log (end / start); },
            [] (float start, float end, float v) { return jlimit (start, end, v); });
    }

    NormalisableRange<float> logRangeWithOff (float lo, float hi)
    {
        static constexpr float offSpan = 0.04f;
        return NormalisableRange<float> (0.0f, hi,
            [lo] (float, float end, float v) { return v < offSpan ? 0.0f : lo * std::pow (end / lo, (v - offSpan) / (1.0f - offSpan)); },
            [lo] (float, float end, float v) { return v < lo ? 0.0f : offSpan + (1.0f - offSpan) * std::log (v / lo) / std::log (end / lo); },
            [lo] (float, float end, float v) { return v < 0.5f * lo ? 0.0f : jlimit (lo, end, v); });
    }

    NormalisableRange<float> skewedRange (float lo, float hi, float centre, float step = 0.0f)
    {
        NormalisableRange<float> r (lo, hi, step);
        r.setSkewForCentre (centre);
        return r;
    }

    NormalisableRange<float> powRange (float a, float b)
    {
        return NormalisableRange<float> (a, a * b,
            [a, b] (float, float, float v) { return a * std::pow (b, v); },
            [a, b] (float, float, float x) { return std::log (std::max (x, a) / a) / std::log (b); },
            [a, b] (float, float, float x) { return jlimit (a, a * b, x); });
    }

    StringArray noteNames()
    {
        StringArray s;
        for (auto& n : kNoteValues)
            s.add (n.name);
        return s;
    }

    std::unique_ptr<AudioParameterFloat> floatParam (const char* id, const String& name, NormalisableRange<float> range,
                                                     float def, const String& label,
                                                     std::function<String (float, int)> toText,
                                                     std::function<float (const String&)> fromText)
    {
        auto parse = [range, def, read = std::move (fromText)] (const String& text) {
            return parseTyped (text).ok || isOffText (text) ? clampToRange (range, read (text)) : def;
        };
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, range, def,
            AudioParameterFloatAttributes().withLabel (label).withStringFromValueFunction (std::move (toText))
                                           .withValueFromStringFunction (std::move (parse)));
    }

    std::unique_ptr<AudioParameterBool> boolParam (const char* id, const String& name, bool def)
    {
        return std::make_unique<AudioParameterBool> (ParameterID { id, 1 }, name, def);
    }
}

AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto ms   = [] (float v, int) {
        if (v >= 1000.0f || v < 10.0f) return formatMs (v);
        return String (roundToInt (v)) + " ms";
    };
    auto sec  = [] (float v, int) { return formatSeconds (v); };
    auto hz   = [] (float v, int) { return formatHz (v); };
    auto roll = [] (float v, int) { return formatRolloff (v); };
    auto db   = [] (float v, int) { return formatDb (v); };
    auto pct  = [] (float v, int) { return String (roundToInt (v)) + " %"; };
    auto mult = [] (float v, int) { return String (v, 2) + "x"; };
    auto q    = [] (float v, int) { return String (v, 2); };

    auto msIn   = [] (const String& t) { return parseMs (t); };
    auto secIn  = [] (const String& t) { return parseSeconds (t); };
    auto hzIn   = [] (const String& t) { return parseHz (t); };
    auto rollIn = [] (const String& t) { return isOffText (t) ? kRolloffBypassHz + 2000.0f : parseHz (t); };
    auto numIn  = [] (const String& t) { return parseNumber (t); };
    auto offIn  = [] (float off) { return [off] (const String& t) { return isOffText (t) ? off : parseNumber (t); }; };
    auto cutIn  = [] (const String& t) { return isOffText (t) ? 0.0f : std::abs (parseNumber (t)); };
    auto metresIn = [] (const String& t) {
        if (isOffText (t)) return 0.0f;
        const auto v = parseTyped (t);
        return (float) (v.is ("cm") ? v.number / 100.0 : v.number);
    };

    // ---- main
    layout.add (floatParam (ParamID::predelay, "Pre-Delay", skewedRange (0.0f, 500.0f, 80.0f), 0.0f, "ms", ms, msIn));
    layout.add (boolParam (ParamID::predelaySync, "Pre-Delay Sync", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::predelayNote, 1 }, "Pre-Delay Note", noteNames(), 4));
    layout.add (floatParam (ParamID::irOffset, "IR Offset", NormalisableRange<float> (-kMaxOffsetMs, kMaxOffsetMs, 0.0f, 0.4f, true), 0.0f, "ms",
                            [] (float v, int) { return formatOffsetMs (v); }, msIn));
    layout.add (floatParam (ParamID::decay, "Decay", skewedRange (0.2f, 30.0f, 3.0f), 2.0f, "s", sec, secIn));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::decayMode, 1 }, "Decay Mode", decayModeNames(), 0,
                                                        AudioParameterChoiceAttributes().withAutomatable (false)));
    layout.add (floatParam (ParamID::early, "Early", NormalisableRange<float> (kLevelOffDb, 6.0f, 0.0f), 0.0f, "dB",
                            [] (float v, int) { return formatDb (v, kLevelOffDb); }, offIn (kLevelOffDb)));
    layout.add (floatParam (ParamID::late, "Late", NormalisableRange<float> (kLevelOffDb, 6.0f, 0.0f), 0.0f, "dB",
                            [] (float v, int) { return formatDb (v, kLevelOffDb); }, offIn (kLevelOffDb)));
    layout.add (floatParam (ParamID::mix, "Mix", NormalisableRange<float> (0.0f, 100.0f), 35.0f, "%", pct, numIn));
    layout.add (floatParam (SkyID::level, "Level", NormalisableRange<float> (-48.0f, 24.0f), 0.0f, "dB", db, numIn));
    layout.add (floatParam (SkyID::width, "Width", NormalisableRange<float> (0.0f, 100.0f), 100.0f, "%", pct, numIn));
    layout.add (floatParam (ParamID::gain, "Output", NormalisableRange<float> (-24.0f, 12.0f), 0.0f, "dB", db, numIn));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { SkyID::input, 1 }, "Input",
                                                        StringArray { "True Stereo", "Mono to Stereo", "No Crossfeed" }, 0));

    // ---- reverb
    layout.add (floatParam (ParamID::erRolloff, "Early Roll-Off", logRange (80.0f, 22000.0f), 22000.0f, "Hz", roll, rollIn));
    layout.add (floatParam (ParamID::lateRolloff, "Late Roll-Off", logRange (80.0f, 22000.0f), 22000.0f, "Hz", roll, rollIn));
    layout.add (std::make_unique<AudioParameterInt> (ParameterID { ParamID::erPattern, 1 }, "Early Pattern", 0, kNumErPatterns, 0,
        AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return v == 0 ? String ("Preset") : String (v); })
                                      .withValueFromStringFunction ([] (const String& t) { return jlimit (0, kNumErPatterns, roundToInt (parseNumber (t))); })));
    layout.add (floatParam (ParamID::delayTime, "Delay Time", skewedRange (100.0f, 1000.0f, 400.0f), 250.0f, "ms", ms, msIn));
    layout.add (boolParam (ParamID::delaySync, "Delay Sync", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::delayNote, 1 }, "Delay Note", noteNames(), 7));
    layout.add (floatParam (ParamID::delayLevel, "Delay Level", NormalisableRange<float> (kDelayOffDb, 0.0f), kDelayOffDb, "dB",
                            [] (float v, int) { return formatDb (v, kDelayOffDb); }, offIn (kDelayOffDb)));

    // ---- multi-band decay
    layout.add (floatParam (ParamID::lowFreq, "Low Freq", logRange (80.0f, 4800.0f), 400.0f, "Hz", hz, hzIn));
    layout.add (floatParam (ParamID::lowMult, "Low Mult", logRange (0.2f, 4.0f), 1.0f, "x", mult, numIn));
    layout.add (floatParam (ParamID::highFreq, "High Freq", logRange (200.0f, 16000.0f), 4000.0f, "Hz", hz, hzIn));
    layout.add (floatParam (ParamID::highMult, "High Mult", logRange (0.2f, 4.0f), 1.0f, "x", mult, numIn));

    // ---- VLF reverb
    layout.add (floatParam (SkyID::vlfLevel, "VLF Level", NormalisableRange<float> (kVlfOffDb, 12.0f), kVlfOffDb, "dB",
                            [] (float v, int) { return formatDb (v, kVlfOffDb + 0.03f); }, offIn (kVlfOffDb)));
    layout.add (floatParam (SkyID::vlfTime, "VLF Time", powRange (0.5f, 40.0f), 3.0f, "s", sec, secIn));

    // ---- modulation, smooth
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { ParamID::modMode, 1 }, "Mod Mode",
                                                        StringArray { "Vibrato", "Chorus", "Drift (most natural)", "Drift + Chorus" },
                                                        (int) ModMode::Drift));
    layout.add (floatParam (ParamID::modDepth, "Mod Depth", NormalisableRange<float> (0.0f, 100.0f), 0.0f, "%", pct, numIn));
    layout.add (floatParam (ParamID::modRate, "Mod Rate", logRange (0.05f, 4.0f), 0.3f, "Hz",
                            [] (float v, int) { return String (v, 2) + " Hz"; }, hzIn));
    layout.add (floatParam (ParamID::smooth, "Smooth", NormalisableRange<float> (0.0f, 100.0f), 0.0f, "%",
                            [] (float v, int) { return v < 0.5f ? String ("Off") : String (roundToInt (v)) + " %"; }, offIn (0.0f)));

    // ---- dynamics
    layout.add (floatParam (ParamID::duckAmount, "Duck Amount", NormalisableRange<float> (0.0f, 40.0f), 0.0f, "dB",
                            [] (float v, int) { return v < 0.05f ? String ("Off") : "-" + String (v, 1) + " dB"; }, cutIn));
    layout.add (floatParam (ParamID::duckThreshold, "Duck Threshold", NormalisableRange<float> (-60.0f, 0.0f), -30.0f, "dB", db, numIn));
    layout.add (floatParam (ParamID::duckRelease, "Duck Release", skewedRange (20.0f, 3000.0f, 300.0f), 300.0f, "ms", ms, msIn));
    layout.add (boolParam (ParamID::duckSidechain, "Duck Sidechain", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { SkyID::duckMode, 1 }, "Duck Mode",
                                                        StringArray { "Late (reverb and VLF)", "Wet (whole reverb)" }, 0));
    layout.add (floatParam (SkyID::gateAmount, "Gate", NormalisableRange<float> (0.0f, 100.0f), 0.0f, "%",
                            [] (float v, int) { return v < 0.5f ? String ("Off") : String (roundToInt (v)) + " %"; }, offIn (0.0f)));
    layout.add (floatParam (SkyID::gateAttack, "Gate Attack", powRange (1.0f, 500.0f), std::pow (500.0f, 0.3f), "ms", ms, msIn));
    layout.add (floatParam (SkyID::gateRelease, "Gate Release", powRange (10.0f, 200.0f), 10.0f * std::pow (200.0f, 0.4f), "ms", ms, msIn));

    // ---- tone
    layout.add (floatParam (SkyID::loShelfFreq, "Low Shelf", powRange (20.0f, 100.0f), 200.0f, "Hz", hz, hzIn));
    layout.add (floatParam (SkyID::loShelfGain, "Low Gain", NormalisableRange<float> (-18.0f, 18.0f), 0.0f, "dB", db, numIn));
    layout.add (floatParam (SkyID::hiShelfFreq, "High Shelf", powRange (1000.0f, 20.0f), 1000.0f * std::sqrt (20.0f), "Hz", hz, hzIn));
    layout.add (floatParam (SkyID::hiShelfGain, "High Gain", NormalisableRange<float> (-18.0f, 18.0f), 0.0f, "dB", db, numIn));

    // ---- master EQ
    layout.add (boolParam (SkyID::eqOn, "Master EQ", false));
    layout.add (boolParam (SkyID::eqLoCutOn, "EQ Lo Cut On", false));
    layout.add (floatParam (SkyID::eqLoCutFreq, "EQ Lo Cut", powRange (20.0f, 25.0f), 20.0f, "Hz", hz, hzIn));
    layout.add (boolParam (SkyID::eqLowOn, "EQ Low On", false));
    layout.add (boolParam (SkyID::eqLowShelf, "EQ Low Shelf", false));
    layout.add (floatParam (SkyID::eqLowFreq, "EQ Low Freq", powRange (40.0f, 50.0f), 200.0f, "Hz", hz, hzIn));
    layout.add (floatParam (SkyID::eqLowGain, "EQ Low Gain", NormalisableRange<float> (-18.0f, 18.0f), 0.0f, "dB", db, numIn));
    layout.add (floatParam (SkyID::eqLowQ, "EQ Low Q", powRange (0.1f, 40.0f), 0.7071f, "", q, numIn));
    layout.add (boolParam (SkyID::eqMidOn, "EQ Mid On", false));
    layout.add (floatParam (SkyID::eqMidFreq, "EQ Mid Freq", powRange (200.0f, 40.0f), 1000.0f, "Hz", hz, hzIn));
    layout.add (floatParam (SkyID::eqMidGain, "EQ Mid Gain", NormalisableRange<float> (-18.0f, 18.0f), 0.0f, "dB", db, numIn));
    layout.add (floatParam (SkyID::eqMidQ, "EQ Mid Q", powRange (0.1f, 40.0f), 0.7071f, "", q, numIn));
    layout.add (boolParam (SkyID::eqHighOn, "EQ High On", false));
    layout.add (boolParam (SkyID::eqHighShelf, "EQ High Shelf", false));
    layout.add (floatParam (SkyID::eqHighFreq, "EQ High Freq", powRange (1000.0f, 16.0f), 4000.0f, "Hz", hz, hzIn));
    layout.add (floatParam (SkyID::eqHighGain, "EQ High Gain", NormalisableRange<float> (-18.0f, 18.0f), 0.0f, "dB", db, numIn));
    layout.add (floatParam (SkyID::eqHighQ, "EQ High Q", powRange (0.1f, 40.0f), 0.7071f, "", q, numIn));
    layout.add (boolParam (SkyID::eqHiCutOn, "EQ Hi Cut On", false));
    layout.add (floatParam (SkyID::eqHiCutFreq, "EQ Hi Cut", powRange (2000.0f, 10.0f), 20000.0f, "Hz", hz, hzIn));

    // ---- direct sound
    layout.add (floatParam (ParamID::directHighs, "Direct Highs", NormalisableRange<float> (DirectSettings::kHighsMinDb, DirectSettings::kHighsMaxDb),
                            0.0f, "dB", db, numIn));
    layout.add (floatParam (ParamID::directAir, "Direct Air", NormalisableRange<float> (0.0f, DirectSettings::kAirMaxDb), 0.0f, "dB",
                            [] (float v, int) { return v < 0.05f ? String ("Off") : "-" + String (v, 1) + " dB"; }, cutIn));
    layout.add (floatParam (ParamID::directDelay, "Direct Delay", skewedRange (0.0f, DirectSettings::kDelayMaxMs, 30.0f), 0.0f, "ms", ms, msIn));
    layout.add (floatParam (ParamID::directGap, "Reverb Gap", skewedRange (0.0f, DirectSettings::kGapMaxMs, 20.0f), 0.0f, "ms", ms, msIn));

    // ---- space: hall model and distance mode
    layout.add (boolParam (ParamID::hallOn, "Hall On", false));
    layout.add (floatParam (ParamID::hallVolume, "Hall Volume", logRange (150.0f, 50000.0f), 16000.0f, "m3",
                            [] (float v, int) { return formatVolume (v); },
                            [] (const String& t) { const auto v = parseTyped (t); return (float) (v.kilo() ? v.number * 1000.0 : v.number); }));
    layout.add (floatParam (ParamID::hallAbsorption, "Hall Absorption", skewedRange (0.03f, 0.9f, 0.27f), 0.27f, "",
                            [] (float v, int) { return formatAbsorption (v); }, numIn));
    auto metres = [] (float v, int) { return formatMetres (v); };
    auto metresOrOff = [] (float v, int) { return v <= 0.0f ? String ("Off") : formatMetres (v); };
    layout.add (boolParam (ParamID::distOn, "Distance On", false));
    layout.add (floatParam (ParamID::distance, "Distance", logRange (0.5f, 60.0f), 8.0f, "m", metres, metresIn));
    layout.add (floatParam (ParamID::distWidth, "Source Size", logRangeWithOff (0.2f, 40.0f), 0.0f, "m", metresOrOff, metresIn));
    layout.add (floatParam (ParamID::distMic, "Mic Distance", logRangeWithOff (0.1f, 10.0f), 0.0f, "m", metresOrOff, metresIn));

    // ---- surround
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { SurID::mode, 1 }, "Surround Propagation", surroundModeNames(), 0));
    layout.add (floatParam (SurID::xfeed, "Surround Crossfeed", NormalisableRange<float> (kXfeedOffDb, 3.0f), -3.0f, "dB",
                            [] (float v, int) { return formatDb (v, kXfeedOffDb + 0.05f); }, offIn (kXfeedOffDb)));
    layout.add (floatParam (SurID::xdelay, "Surround Crossfeed Delay", skewedRange (0.0f, 100.0f, 20.0f), 10.0f, "ms", ms, msIn));
    layout.add (boolParam (SurID::toCentre, "Surround Crossfeed To Centre", true));
    layout.add (boolParam (SurID::hardCentre, "Surround Mono To Centre", false));
    layout.add (boolParam (SurID::flip, "Surround Flip Side / Rear", false));
    for (int r = 0; r < kNumRows; ++r)
    {
        const String row = surroundRowName (r);
        layout.add (floatParam (SurID::trim[r], row + " Wet Trim", NormalisableRange<float> (kTrimOffDb, 12.0f), 0.0f, "dB",
                                [] (float v, int) { return formatDb (v, kTrimOffDb + 0.05f); }, offIn (kTrimOffDb)));
        layout.add (floatParam (SurID::delay[r], row + " Wet Delay", skewedRange (0.0f, 50.0f, 12.0f), 0.0f, "ms", ms, msIn));
        layout.add (floatParam (SurID::width[r], row + " Wet Width", NormalisableRange<float> (0.0f, 200.0f), 100.0f, "%", pct, numIn));
    }

    return layout;
}

ParamGroup groupOf (const String& id)
{
    using G = ParamGroup;
    static const std::map<String, G> own {
        { SkyID::input, G::Character }, { SkyID::level, G::Output }, { SkyID::duckMode, G::Ducker },
        { SkyID::width, G::Output }, { SkyID::vlfLevel, G::Levels }, { SkyID::vlfTime, G::Levels },
        { SkyID::gateAmount, G::Ducker }, { SkyID::gateAttack, G::Ducker }, { SkyID::gateRelease, G::Ducker },
        { SkyID::loShelfFreq, G::EQ }, { SkyID::loShelfGain, G::EQ }, { SkyID::hiShelfFreq, G::EQ },
        { SkyID::hiShelfGain, G::EQ },
    };
    if (const auto it = own.find (id); it != own.end()) return it->second;
    if (id.startsWith ("meq")) return G::EQ;
    if (isSurroundParameter (id)) return G::Output;
    return concert7::groupOf (id);
}

bool isIRParameter (const String& id)
{
    return id == SkyID::input || concert7::isIRParameter (id);
}
}
