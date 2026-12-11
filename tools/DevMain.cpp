// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later

#include <juce_core/juce_core.h>
#include <juce_events/juce_events.h>
#include <atomic>
#include <chrono>
#include <iostream>
#include <mutex>
#include <thread>
#include "dsp/ConvolutionEngine.h"
#include "dsp/IRDesigner.h"
#include "skyloom/Library.h"
#include "Processor.h"
#include "Editor.h"
#include "skyloom/BuiltinLevels.h"
#include <random>
#if defined (__GLIBC__)
 #include <malloc.h>
#endif

using namespace juce;
using namespace concert7;
using skyloom::Library;
using skyloom::Program;
using skyloom::Routing;

namespace
{
double seconds (std::chrono::steady_clock::time_point a)
{
    return std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count();
}

double db (double x) { return x > 0.0 ? 20.0 * std::log10 (x) : -400.0; }

struct Result
{
    String name;
    bool ok = false;
    String error;
    double seconds = 0.0, nativeRT = 0.0;
    double gainDb = 0.0, gainResidualDb = -400.0, neutralMaxDiff = 0.0;
    double tAnalyse = 0.0, tShorter = 0.0, tLonger = 0.0, tLongerMod = 0.0;
    double longerSeconds = 0.0;
};

Result checkOne (const Program& p, Routing routing, double hostRate, bool timings)
{
    Result r;
    r.name = p.id + (routing == Routing::MonoToStereo ? " ms" : "");
    const auto& file = routing == Routing::TrueStereo ? p.trueStereo : p.monoToStereo;

    std::array<std::vector<float>, 4> raw;
    double sr = 0.0;
    if (! skyloom::readProgramFile (file, raw, sr, routing, r.error)) return r;

    auto t0 = std::chrono::steady_clock::now();
    auto src = skyloom::loadProgram (p, routing, hostRate, r.error);
    r.tAnalyse = seconds (t0);
    if (src == nullptr) return r;
    r.seconds = src->length() / hostRate;
    r.nativeRT = src->nativeRT;

    if (std::abs (sr - hostRate) < 0.5)
    {
        double xy = 0.0, xx = 0.0;
        const size_t n = std::min (raw[0].size(), (size_t) src->length());
        for (int c = 0; c < 4; ++c)
            for (size_t i = 0; i < n; ++i)
            {
                xy += (double) raw[(size_t) c][i] * src->ch[(size_t) c][i];
                xx += (double) raw[(size_t) c][i] * raw[(size_t) c][i];
            }
        const double g = xx > 0.0 ? xy / xx : 0.0;
        double e = 0.0, s = 0.0;
        for (int c = 0; c < 4; ++c)
            for (size_t i = 0; i < (size_t) src->length(); ++i)
            {
                const double ref = i < raw[(size_t) c].size() ? g * raw[(size_t) c][i] : 0.0;
                const double d = src->ch[(size_t) c][i] - ref;
                e += d * d;
                s += ref * ref;
            }
        r.gainDb = db (g);
        r.gainResidualDb = s > 0.0 ? 10.0 * std::log10 (std::max (e, 1e-300) / s) : 0.0;
    }

    DesignParams neutral;
    neutral.decay = src->nativeRT;
    auto ir = designIR (*src, nullptr, neutral);
    double md = (double) std::abs (ir->length() - src->length());
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < std::min (ir->length(), src->length()); ++i)
            md = std::max (md, (double) std::abs (ir->ch[(size_t) c][(size_t) i] - src->ch[(size_t) c][(size_t) i]));
    r.neutralMaxDiff = md;

    if (timings)
    {
        auto p1 = neutral;
        p1.decay = src->nativeRT * 0.5f;
        t0 = std::chrono::steady_clock::now();
        designIR (*src, nullptr, p1);
        r.tShorter = seconds (t0);

        auto p2 = neutral;
        p2.decay = src->nativeRT * 2.0f;
        t0 = std::chrono::steady_clock::now();
        auto longer = designIR (*src, nullptr, p2);
        r.tLonger = seconds (t0);
        r.longerSeconds = longer->length() / hostRate;

        p2.splitLate = p2.lateVariant = true;
        t0 = std::chrono::steady_clock::now();
        designIR (*src, nullptr, p2);
        r.tLongerMod = seconds (t0);
    }
    r.ok = true;
    return r;
}

String largeHallId (skyloom::SkyloomProcessor& proc)
{
    const auto& lib = proc.library();
    return lib.find ("Halls/Large Hall") != nullptr ? String ("Halls/Large Hall") : String ("LS/Halls1/01 Large Hall");
}

int cmdScan (const File& dir)
{
    Library lib;
    lib.scan (dir);
    int ts = 0, ms = 0;
    for (const auto& p : lib.getPrograms())
    {
        ts += p.trueStereo.isValid();
        ms += p.monoToStereo.isValid();
    }
    std::cout << lib.getPrograms().size() << " programs, " << ts << " true stereo, " << ms << " mono to stereo" << std::endl;
    for (const auto& c : lib.getCategories())
    {
        int n = 0;
        for (const auto& p : lib.getPrograms()) n += p.category == c;
        std::cout << "  " << c << " " << n << std::endl;
    }
    std::cout << "early patterns: " << lib.getErPatternPrograms().size() << std::endl;
    for (const auto& p : lib.getPrograms())
        if (! p.trueStereo.isValid() || ! p.monoToStereo.isValid())
            std::cout << "  incomplete: " << p.id << std::endl;
    return 0;
}

int cmdCheck (const File& dir, double hostRate, int threads, bool timings)
{
    Library lib;
    lib.scan (dir);
    struct Job { const Program* p; Routing r; };
    std::vector<Job> jobs;
    for (const auto& p : lib.getPrograms())
        for (auto r : { Routing::TrueStereo, Routing::MonoToStereo })
            jobs.push_back ({ &p, r });

    std::vector<Result> results (jobs.size());
    std::atomic<size_t> next { 0 };
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back ([&] {
            for (size_t i; (i = next++) < jobs.size();)
                results[i] = checkOne (*jobs[i].p, jobs[i].r, hostRate, timings);
        });
    for (auto& t : pool) t.join();

    int failed = 0;
    double worstNeutral = 0.0, worstResidual = -400.0;
    double maxAnalyse = 0.0, maxLonger = 0.0, maxLongerMod = 0.0, sumAnalyse = 0.0, sumLonger = 0.0;
    double maxLen = 0.0, maxLongerLen = 0.0;
    double gMin = 1e9, gMax = -1e9;
    String worstLonger;
    for (const auto& r : results)
    {
        if (! r.ok)
        {
            ++failed;
            std::cout << "FAIL " << r.name << ": " << r.error << std::endl;
            continue;
        }
        std::cout << String (r.seconds, 2).paddedLeft (' ', 6) << " s  RT " << String (r.nativeRT, 2).paddedLeft (' ', 5)
                  << "  gain " << String (r.gainDb, 2).paddedLeft (' ', 7) << " dB  resid " << String (r.gainResidualDb, 1).paddedLeft (' ', 7)
                  << "  neutral " << String (r.neutralMaxDiff, 9);
        if (timings)
            std::cout << "  analyse " << String (r.tAnalyse, 2) << "  x0.5 " << String (r.tShorter, 2) << "  x2 " << String (r.tLonger, 2)
                      << " (" << String (r.longerSeconds, 1) << " s)  x2 mod " << String (r.tLongerMod, 2);
        std::cout << "  " << r.name << std::endl;
        worstNeutral = std::max (worstNeutral, r.neutralMaxDiff);
        worstResidual = std::max (worstResidual, r.gainResidualDb);
        gMin = std::min (gMin, r.gainDb);
        gMax = std::max (gMax, r.gainDb);
        maxAnalyse = std::max (maxAnalyse, r.tAnalyse);
        sumAnalyse += r.tAnalyse;
        sumLonger += r.tLonger;
        if (r.tLonger > maxLonger) { maxLonger = r.tLonger; worstLonger = r.name; }
        maxLongerMod = std::max (maxLongerMod, r.tLongerMod);
        maxLen = std::max (maxLen, r.seconds);
        maxLongerLen = std::max (maxLongerLen, r.longerSeconds);
    }
    const int n = (int) results.size() - failed;
    std::cout << "\n" << results.size() << " responses, " << failed << " failed, " << threads << " threads" << std::endl;
    std::cout << "loaded = file x gain, residual at most " << String (worstResidual, 1) << " dB, gain " << String (gMin, 2)
              << " .. " << String (gMax, 2) << " dB" << std::endl;
    std::cout << "neutral design = loaded response, max difference " << String (worstNeutral, 12) << std::endl;
    std::cout << "longest response " << String (maxLen, 2) << " s" << std::endl;
    if (timings && n > 0)
        std::cout << "analysis mean " << String (sumAnalyse / n, 3) << " s, max " << String (maxAnalyse, 3) << " s; decay x2 mean "
                  << String (sumLonger / n, 3) << " s, max " << String (maxLonger, 3) << " s (" << worstLonger << ", "
                  << String (maxLongerLen, 1) << " s long), with modulation streams max " << String (maxLongerMod, 3) << " s"
                  << std::endl;
    return failed == 0 && worstNeutral < 1e-6 ? 0 : 1;
}

int cmdConv (const File& dir, const String& id, double hostRate, int block, bool verbose)
{
    Library lib;
    lib.scan (dir);
    const auto* p = lib.find (id);
    if (p == nullptr) { std::cout << "no program " << id << std::endl; return 1; }

    int worst = 0;
    for (auto routing : { Routing::TrueStereo, Routing::MonoToStereo })
    {
        String err;
        auto src = skyloom::loadProgram (*p, routing, hostRate, err);
        if (src == nullptr) { std::cout << err << std::endl; return 1; }
        DesignParams neutral;
        neutral.decay = src->nativeRT;
        std::shared_ptr<const BuiltIR> ir = designIR (*src, nullptr, neutral);

        for (int side = 0; side < 2; ++side)
        {
            ConvolutionEngine eng;
            eng.prepare (hostRate, block);
            eng.loadIR (ir, {});
            const int settle = ((int) (ConvolutionEngine::kCrossfadeSeconds * hostRate) / block + 2) * block;
            const int len = ir->length();
            const int total = settle + ((len + 2 * block) / block + 1) * block;
            std::vector<float> inL ((size_t) total, 0.0f), inR ((size_t) total, 0.0f), outL ((size_t) total), outR ((size_t) total);
            (side == 0 ? inL : inR)[(size_t) settle] = 1.0f;
            for (int pos = 0; pos < total; pos += block)
                eng.process (inL.data() + pos, inR.data() + pos, outL.data() + pos, outR.data() + pos, block, true);

            const auto& refL = ir->ch[(size_t) (side == 0 ? 0 : 2)];
            const auto& refR = ir->ch[(size_t) (side == 0 ? 1 : 3)];
            double e = 0.0, s = 0.0, before = 0.0;
            for (int i = 0; i < settle; ++i) before = std::max (before, (double) std::abs (outL[(size_t) i]) + std::abs (outR[(size_t) i]));
            for (int i = 0; i < total - settle; ++i)
            {
                const double a = i < len ? refL[(size_t) i] : 0.0, b = i < len ? refR[(size_t) i] : 0.0;
                const double dl = outL[(size_t) (settle + i)] - a, dr = outR[(size_t) (settle + i)] - b;
                e += dl * dl + dr * dr;
                s += a * a + b * b;
            }
            const double resid = 10.0 * std::log10 (std::max (e, 1e-300) / s);
            if (verbose)
            {
                const int seg = (int) (0.05 * hostRate);
                for (int a = 0; a < total - settle; a += seg)
                {
                    double es = 0.0, ss = 0.0, ml = 0.0;
                    for (int i = a; i < std::min (total - settle, a + seg); ++i)
                    {
                        const double x = i < len ? refL[(size_t) i] : 0.0, y = i < len ? refR[(size_t) i] : 0.0;
                        const double dl = outL[(size_t) (settle + i)] - x, dr = outR[(size_t) (settle + i)] - y;
                        es += dl * dl + dr * dr;
                        ss += x * x + y * y;
                        ml = std::max (ml, std::abs (dl) + std::abs (dr));
                    }
                    std::cout << "    " << String (a / hostRate, 2) << " s  err " << String (10.0 * std::log10 (std::max (es, 1e-300) / s), 1)
                              << " dB of total, local " << String (ss > 0 ? 10.0 * std::log10 (std::max (es, 1e-300) / ss) : 0.0, 1)
                              << " dB, max " << String (ml, 12) << std::endl;
                }
            }
            std::cout << id << (routing == Routing::MonoToStereo ? " ms" : "") << ", impulse " << (side == 0 ? "L" : "R")
                      << ", block " << block << ": output vs response " << String (resid, 1) << " dB, before the impulse "
                      << String (before, 12) << std::endl;
            if (resid > -100.0 || before > 0.0) worst = 1;
        }
    }
    return worst;
}
}

namespace
{
struct Rendered
{
    std::vector<float> l, r;
};

Rendered renderImpulse (skyloom::SkyloomProcessor& proc, int block, double rate, double seconds, int side)
{
    const int total = (int) (seconds * rate) / block * block;
    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    Rendered out;
    out.l.resize ((size_t) total);
    out.r.resize ((size_t) total);
    for (int pos = 0; pos < total; pos += block)
    {
        buf.clear();
        if (pos == 0) buf.setSample (side, 0, 1.0f);
        proc.processBlock (buf, midi);
        std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + block, out.l.begin() + pos);
        std::copy (buf.getReadPointer (1), buf.getReadPointer (1) + block, out.r.begin() + pos);
    }
    return out;
}

void settle (skyloom::SkyloomProcessor& proc, int block, double rate)
{
    proc.waitUntilIdle (20000);
    AudioBuffer<float> buf (std::max (proc.getTotalNumInputChannels(), proc.getTotalNumOutputChannels()), block);
    MidiBuffer midi;
    for (int i = 0; i < (int) (0.3 * rate) / block; ++i)
    {
        buf.clear();
        proc.processBlock (buf, midi);
    }
    proc.waitUntilIdle (20000);
    for (int i = 0; i < (int) (0.3 * rate) / block; ++i)
    {
        buf.clear();
        proc.processBlock (buf, midi);
    }
}

void setParam (skyloom::SkyloomProcessor& proc, const char* id, float value)
{
    auto* p = proc.getAPVTS().getParameter (id);
    p->setValueNotifyingHost (p->convertTo0to1 (value));
}

double energyDb (const std::vector<float>& x, size_t from, size_t to)
{
    double e = 0.0;
    for (size_t i = from; i < std::min (to, x.size()); ++i) e += (double) x[i] * x[i];
    return 10.0 * std::log10 (std::max (e, 1e-30));
}

size_t lastAbove (const std::vector<float>& x, float thr)
{
    for (size_t i = x.size(); i-- > 0;)
        if (std::abs (x[i]) > thr) return i;
    return 0;
}

int cmdPlugin (double rate, int block)
{
    MessageManager::getInstance();
    int failures = 0;
    auto fail = [&] (const String& m) { ++failures; std::cout << "FAIL " << m << std::endl; };

    skyloom::SkyloomProcessor proc;
    proc.setPlayConfigDetails (2, 2, rate, block);
    proc.prepareToPlay (rate, block);
    std::cout << "IR source: " << proc.getShared().getIRFolder (proc.usingCaptures()).getFullPathName() << (proc.library().isPack() ? " (pack)" : " (folder)") << ", "
              << proc.library().getPrograms().size() << " programs, host programs " << proc.getNumPrograms() << std::endl;
    settle (proc, block, rate);
    const auto st = proc.getStatus();
    std::cout << "default: " << st.category << " " << st.number << " " << st.presetName << ", decay param "
              << proc.getAPVTS().getParameter (ParamID::decay)->getCurrentValueAsText() << " (native " << st.nativeRT << ")" << std::endl;
    std::cout << "Weave off here: these checks compare with the static response" << std::endl;
    proc.setWeaveForChecks (false);
    settle (proc, block, rate);

    {
        setParam (proc, ParamID::mix, 100.0f);
        settle (proc, block, rate);
        auto ir = proc.getCurrentIR();
        for (int side = 0; side < 2; ++side)
        {
            auto out = renderImpulse (proc, block, rate, ir->length() / rate + 0.5, side);
            const auto& refL = ir->ch[(size_t) (side == 0 ? 0 : 2)];
            const auto& refR = ir->ch[(size_t) (side == 0 ? 1 : 3)];
            double e = 0, s = 0;
            for (size_t i = 0; i < out.l.size(); ++i)
            {
                const double a = i < refL.size() ? refL[i] : 0.0, b = i < refR.size() ? refR[i] : 0.0;
                e += (out.l[i] - a) * (out.l[i] - a) + (out.r[i] - b) * (out.r[i] - b);
                s += a * a + b * b;
            }
            const double resid = 10.0 * std::log10 (std::max (e, 1e-300) / s);
            std::cout << "mix 100 %, impulse " << (side == 0 ? "L" : "R") << ": plugin output vs designed response "
                      << String (resid, 1) << " dB" << std::endl;
            if (resid > -75.0) fail ("plugin output differs from the response");
        }
        setParam (proc, ParamID::mix, 35.0f);
    }

    {
        const auto& programs = proc.library().getPrograms();
        double minDb = 1e9, maxDb = -1e9;
        String minName, maxName;
        int silent = 0, nonFinite = 0;
        for (int routing = 0; routing < 2; ++routing)
        {
            setParam (proc, skyloom::SkyID::input, (float) routing);
            for (int i = 0; i < (int) programs.size(); ++i)
            {
                proc.setCurrentProgram (i);
                settle (proc, block, rate);
                setParam (proc, ParamID::mix, 100.0f);
                settle (proc, block, rate);
                auto out = renderImpulse (proc, block, rate, 1.0, 0);
                bool finite = true;
                for (size_t k = 0; k < out.l.size(); ++k) finite = finite && std::isfinite (out.l[k]) && std::isfinite (out.r[k]);
                const double db = 10.0 * std::log10 (std::pow (10.0, energyDb (out.l, 0, out.l.size()) / 10.0)
                                                     + std::pow (10.0, energyDb (out.r, 0, out.r.size()) / 10.0));
                const auto s = proc.getStatus();
                const String name = s.category + "/" + s.presetName + (routing ? " ms" : "");
                if (! finite) { ++nonFinite; fail (name + " not finite"); }
                if (db < -60.0) { ++silent; fail (name + " silent"); }
                if (s.category != programs[(size_t) i].category || s.presetName != programs[(size_t) i].name) fail (name + " wrong program loaded");
                if (db < minDb) { minDb = db; minName = name; }
                if (db > maxDb) { maxDb = db; maxName = name; }
            }
        }
        setParam (proc, skyloom::SkyID::input, 0.0f);
        std::cout << "all " << 2 * programs.size() << " programs sound: first second of wet energy " << String (minDb, 1) << " dB ("
                  << minName << ") .. " << String (maxDb, 1) << " dB (" << maxName << "), " << silent << " silent, "
                  << nonFinite << " non-finite" << std::endl;
    }

    {
        proc.selectPreset (largeHallId (proc), true);
        settle (proc, block, rate);
        setParam (proc, ParamID::mix, 100.0f);
        const float native = proc.getStatus().nativeRT;
        for (float factor : { 0.5f, 1.0f, 2.0f })
        {
            setParam (proc, ParamID::decay, native * factor);
            settle (proc, block, rate);
            auto ir = proc.getCurrentIR();
            auto out = renderImpulse (proc, block, rate, 20.0, 0);
            const double peak = std::max (*std::max_element (out.l.begin(), out.l.end()), -*std::min_element (out.l.begin(), out.l.end()));
            const double t60 = lastAbove (out.l, (float) (peak * 1e-3)) / rate;
            std::cout << "Large Hall decay x" << factor << ": param " << proc.getAPVTS().getParameter (ParamID::decay)->getCurrentValueAsText()
                      << ", built response " << String (ir->length() / rate, 2) << " s, -60 dB of peak reached at " << String (t60, 2) << " s" << std::endl;
        }
        setParam (proc, ParamID::decay, native);

        auto ir = proc.getCurrentIR();
        const size_t split = (size_t) (ir->splitSeconds * rate);
        auto windows = [&] (const Rendered& o) {
            return std::pair<double, double> { energyDb (o.l, 0, split), energyDb (o.l, split, split + (size_t) (0.4 * rate)) };
        };
        settle (proc, block, rate);
        const auto off = windows (renderImpulse (proc, block, rate, 2.0, 0));
        setParam (proc, ParamID::duckThreshold, -60.0f);
        setParam (proc, ParamID::duckRelease, 1000.0f);
        setParam (proc, ParamID::duckAmount, 20.0f);
        std::pair<double, double> modes[2];
        for (int m = 0; m < 2; ++m)
        {
            setParam (proc, skyloom::SkyID::duckMode, (float) m);
            settle (proc, block, rate);
            modes[m] = windows (renderImpulse (proc, block, rate, 2.0, 0));
        }
        std::cout << "duck 20 dB, split at " << String (1000.0 * ir->splitSeconds, 1) << " ms: early / late window change, Late mode "
                  << String (modes[0].first - off.first, 2) << " / " << String (modes[0].second - off.second, 2) << " dB, Wet mode "
                  << String (modes[1].first - off.first, 2) << " / " << String (modes[1].second - off.second, 2) << " dB" << std::endl;
        if (std::abs (modes[0].first - off.first) > 1.0) fail ("Late duck touched the early reflections");
        if (modes[0].second - off.second > -6.0) fail ("Late duck did not duck the tail");
        if (modes[1].first - off.first > -3.0) fail ("Wet duck did not duck the early reflections");
        {
            setParam (proc, skyloom::SkyID::duckMode, 0.0f);
            setParam (proc, ParamID::duckAmount, 0.0f);
            setParam (proc, skyloom::SkyID::vlfLevel, 0.0f);
            settle (proc, block, rate);
            const auto vlfOff = renderImpulse (proc, block, rate, 2.0, 0);
            setParam (proc, ParamID::duckAmount, 20.0f);
            settle (proc, block, rate);
            const auto vlfDucked = renderImpulse (proc, block, rate, 2.0, 0);
            std::vector<float> dl (vlfOff.l.size());
            for (size_t i = 0; i < dl.size(); ++i) dl[i] = vlfOff.l[i] - vlfDucked.l[i];
            const double removed = energyDb (dl, 0, split) - energyDb (vlfOff.l, 0, split);
            std::cout << "Late duck with VLF 0 dB: early window " << String (energyDb (vlfDucked.l, 0, split) - energyDb (vlfOff.l, 0, split), 2)
                      << " dB (the VLF layer ducks; removed part " << String (removed, 1) << " dB of the window)" << std::endl;
        }
        setParam (proc, ParamID::duckAmount, 0.0f);
        setParam (proc, skyloom::SkyID::duckMode, 0.0f);
        setParam (proc, skyloom::SkyID::vlfLevel, skyloom::kVlfOffDb);

        setParam (proc, ParamID::mix, 35.0f);
        settle (proc, block, rate);
        const auto plain = renderImpulse (proc, block, rate, 2.0, 0);
        setParam (proc, ParamID::distOn, 1.0f);
        settle (proc, block, rate);
        const auto placed = renderImpulse (proc, block, rate, 2.0, 0);
        setParam (proc, ParamID::distOn, 0.0f);
        settle (proc, block, rate);
        const double dryChange = db (std::abs (placed.l[0]) / std::max (1e-9f, std::abs (plain.l[0])));
        const double wetChange = energyDb (placed.l, 64, placed.l.size()) - energyDb (plain.l, 64, plain.l.size());
        std::cout << "mix 35 %: dry " << String (plain.l[0], 4) << " (Smooth law), Distance on at its reference: dry "
                  << String (dryChange, 2) << " dB, wet " << String (wetChange, 2) << " dB" << std::endl;
        if (std::abs (plain.l[0] - 1.0f) > 0.01f) fail ("Smooth law dry gain at 35 % is not unity");
        if (std::abs (dryChange) > 0.5 || std::abs (wetChange) > 0.5) fail ("Distance on changed the level");
    }

    {
        std::mt19937 rng (7);
        std::uniform_real_distribution<float> u (0.0f, 1.0f);
        auto& params = proc.getParameters();
        AudioBuffer<float> buf (2, block);
        MidiBuffer midi;
        std::normal_distribution<float> noise (0.0f, 0.1f);
        double peak = 0.0;
        bool finite = true;
        for (int round = 0; round < 40; ++round)
        {
            for (int k = 0; k < 6; ++k)
            {
                auto* prm = params[(int) (u (rng) * params.size()) % params.size()];
                prm->setValueNotifyingHost (u (rng));
            }
            for (int b = 0; b < (int) (0.25 * rate) / block; ++b)
            {
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < block; ++i) buf.setSample (c, i, noise (rng));
                proc.processBlock (buf, midi);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < block; ++i)
                    {
                        const float v = buf.getSample (c, i);
                        finite = finite && std::isfinite (v);
                        peak = std::max (peak, (double) std::abs (v));
                    }
            }
        }
        proc.waitUntilIdle (20000);
        std::cout << "random parameter changes with noise in, 40 rounds: output " << (finite ? "finite" : "NOT FINITE")
                  << ", peak " << String (Decibels::gainToDecibels (peak), 1) << " dBFS" << std::endl;
        if (! finite) fail ("non-finite output under parameter changes");
    }

    {
        for (auto* prm : proc.getParameters()) prm->setValueNotifyingHost (prm->getDefaultValue());
        proc.selectPreset (largeHallId (proc), true);
        settle (proc, block, rate);
        MemoryBlock state;
        proc.getStateInformation (state);
        skyloom::SkyloomProcessor other;
        other.setPlayConfigDetails (2, 2, rate, block);
        other.prepareToPlay (rate, block);
        setParam (proc, ParamID::decay, 5.0f);
        setParam (proc, skyloom::SkyID::eqOn, 1.0f);
        proc.selectPreset ("Plates/Vocal Plate", false);
        settle (proc, block, rate);
        proc.getStateInformation (state);
        other.setStateInformation (state.getData(), (int) state.getSize());
        settle (other, block, rate);
        const bool same = other.getPresetId() == proc.getPresetId()
                       && std::abs (other.getAPVTS().getRawParameterValue (ParamID::decay)->load() - 5.0f) < 1e-3f
                       && other.getAPVTS().getRawParameterValue (skyloom::SkyID::eqOn)->load() > 0.5f;
        std::cout << "state round trip: " << (same ? "ok" : "MISMATCH") << " (" << other.getPresetId() << ", decay "
                  << other.getAPVTS().getParameter (ParamID::decay)->getCurrentValueAsText() << ")" << std::endl;
        if (! same) fail ("state round trip");
    }

    {
        for (auto* prm : proc.getParameters()) prm->setValueNotifyingHost (prm->getDefaultValue());
        proc.selectPreset (largeHallId (proc), true);
        settle (proc, block, rate);
        AudioBuffer<float> buf (2, block);
        MidiBuffer midi;
        std::mt19937 rng (3);
        std::normal_distribution<float> noise (0.0f, 0.1f);
        const int blocks = (int) (10.0 * rate) / block;
        double busy = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < block; ++i) buf.setSample (c, i, noise (rng));
            const auto t0 = std::chrono::steady_clock::now();
            proc.processBlock (buf, midi);
            busy += seconds (t0);
        }
        std::cout << "CPU, Large Hall true stereo, block " << block << ": " << String (100.0 * busy / 10.0, 2)
                  << " % of real time on the audio thread (convolver tail threads not counted)" << std::endl;
    }

    std::cout << (failures == 0 ? "plugin checks passed" : String (failures) + " failures") << std::endl;
    return failures == 0 ? 0 : 1;
}
}

namespace
{
int cmdVst3 (const String& path, double rate, int block)
{
    AudioPluginFormatManager fm;
    fm.addFormat (std::make_unique<VST3PluginFormat>());
    OwnedArray<PluginDescription> found;
    VST3PluginFormat vst3;
    vst3.findAllTypesForFile (found, path);
    if (found.isEmpty()) { std::cout << "no VST3 plugin in " << path << std::endl; return 1; }
    String err;
    auto inst = fm.createPluginInstance (*found[0], rate, block, err);
    if (inst == nullptr) { std::cout << "cannot load: " << err << std::endl; return 1; }
    std::cout << "loaded " << inst->getName() << ", " << inst->getParameters().size() << " parameters, " << inst->getNumPrograms()
              << " programs, program 0 = " << inst->getProgramName (0) << std::endl;
    inst->setPlayConfigDetails (2, 2, rate, block);
    inst->prepareToPlay (rate, block);
    Thread::sleep (1500);
    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    std::vector<float> l;
    for (int pos = 0; pos < (int) (4.0 * rate); pos += block)
    {
        buf.clear();
        if (pos == 0) buf.setSample (0, 0, 1.0f);
        inst->processBlock (buf, midi);
        l.insert (l.end(), buf.getReadPointer (0), buf.getReadPointer (0) + block);
    }
    bool finite = true;
    for (float v : l) finite = finite && std::isfinite (v);
    for (double t : { 0.1, 0.5, 1.0, 2.0, 3.0 })
    {
        const size_t a = (size_t) (t * rate);
        std::cout << "  " << t << " s: " << String (energyDb (l, a, a + 4800) - 10.0 * std::log10 (4800.0), 1) << " dB rms" << std::endl;
    }
    std::cout << "output " << (finite ? "finite" : "NOT FINITE") << std::endl;
    for (const auto& set : { AudioChannelSet::quadraphonic(), AudioChannelSet::create5point1(), AudioChannelSet::create7point1(),
                             AudioChannelSet::create7point1point2(), AudioChannelSet::create7point1point4() })
    {
        auto sur = fm.createPluginInstance (*found[0], rate, block, err);
        AudioProcessor::BusesLayout layout = sur->getBusesLayout();
        layout.getChannelSet (true, 0) = set;
        layout.getChannelSet (false, 0) = set;
        if (layout.inputBuses.size() > 1) layout.getChannelSet (true, 1) = set;
        const bool ok = sur->setBusesLayout (layout);
        std::cout << "  sidechain " << sur->getBusesLayout().getChannelSet (true, 1).getDescription() << std::endl;
        const int n = set.size();
        String levels;
        int silent = 0;
        if (ok)
        {
            sur->prepareToPlay (rate, block);
            Thread::sleep (2500);
            AudioBuffer<float> b (std::max (sur->getTotalNumInputChannels(), sur->getTotalNumOutputChannels()), block);
            std::vector<double> e ((size_t) n, 0.0);
            for (int pos = 0; pos < (int) (2.0 * rate); pos += block)
            {
                b.clear();
                if (pos == 0) b.setSample (0, 0, 1.0f);
                sur->processBlock (b, midi);
                for (int c = 0; c < n; ++c)
                    for (int i = 0; i < block; ++i) e[(size_t) c] += (double) b.getSample (c, i) * b.getSample (c, i);
            }
            const int lfe = set.getChannelIndexForType (AudioChannelSet::ChannelType::LFE);
            for (int c = 0; c < n; ++c)
            {
                levels << String (10.0 * std::log10 (e[(size_t) c] + 1e-30), 0) << " ";
                if (c != lfe && e[(size_t) c] < 1e-6) ++silent;
            }
        }
        std::cout << "surround " << set.getDescription() << ": " << (ok ? "accepted" : "REFUSED") << ", " << levels << "dB, "
                  << silent << " silent" << std::endl;
    }
    MemoryBlock state;
    if (std::unique_ptr<AudioProcessorEditor> ed { inst->createEditorIfNeeded() })
    {
        for (int i = 0; i < 10; ++i) MessageManager::getInstance()->runDispatchLoopUntil (30);
        std::cout << "editor opened, " << ed->getWidth() << "x" << ed->getHeight() << std::endl;
        inst->editorBeingDeleted (ed.get());
    }
    else std::cout << "no editor" << std::endl;
    inst->getStateInformation (state);
    std::cout << "state " << state.getSize() << " bytes" << std::endl;
    inst->releaseResources();
    return finite ? 0 : 1;
}
}

namespace
{
double builtC80 (const skyloom::SkyloomProcessor& proc)
{
    const auto ir = proc.getCurrentIR();
    if (ir == nullptr) return 0.0;
    std::vector<double> x (ir->ch[0].begin(), ir->ch[0].end());
    if (ir->hasLate())
    {
        if (ir->late[0].size() > x.size()) x.resize (ir->late[0].size(), 0.0);
        for (size_t i = 0; i < ir->late[0].size(); ++i) x[i] += ir->late[0][i];
    }
    double peak = 0.0;
    for (double v : x) peak = std::max (peak, std::abs (v));
    size_t on = 0;
    while (on < x.size() && std::abs (x[on]) < 0.05 * peak) ++on;
    const size_t k = on + (size_t) (0.08 * ir->sampleRate);
    double a = 0.0, b = 0.0;
    for (size_t i = on; i < x.size(); ++i) (i < k ? a : b) += x[i] * x[i];
    return 10.0 * std::log10 (a / std::max (b, 1e-30));
}

double sourceC80 (const concert7::SourceIR& src)
{
    const auto& x = src.ch[0];
    double peak = 0.0;
    for (float v : x) peak = std::max (peak, (double) std::abs (v));
    size_t on = 0;
    while (on < x.size() && std::abs (x[on]) < 0.05 * peak) ++on;
    const size_t k = on + (size_t) (0.08 * src.sampleRate);
    double e = 0.0, l = 0.0;
    for (size_t i = on; i < x.size(); ++i) (i < k ? e : l) += (double) x[i] * x[i];
    return 10.0 * std::log10 (e / std::max (l, 1e-30));
}

int cmdLevels (const File& outDir, double rate, int block)
{
    MessageManager::getInstance();
    int failures = 0;
    auto fail = [&] (const String& m) { ++failures; std::cout << "FAIL " << m << std::endl; };
    skyloom::SkyloomProcessor proc;
    proc.setPlayConfigDetails (2, 2, rate, block);
    proc.prepareToPlay (rate, block);
    auto& shared = proc.getShared();
    if (! shared.hasCaptures()) { std::cout << "FAIL no LiquidSonics captures found" << std::endl; return 1; }
    proc.setUseCaptures (true);
    const auto& lib = proc.library();
    const auto& table = skyloom::builtinLevels();
    int matched = 0;
    for (const auto& [key, lv] : table)
    {
        bool found = false;
        for (const auto& p : lib.getPrograms()) found = found || skyloom::levelKey (p) == key;
        if (found) ++matched;
        else std::cout << "  no program for " << key << std::endl;
    }
    std::cout << table.size() << " built-in entries, " << matched << " match a program; " << shared.numLevelPrograms() << " of "
              << lib.getPrograms().size() << " programs have levels" << std::endl;
    if (matched != 221 || shared.numLevelPrograms() != 221) fail ("the built-in levels do not cover all 221 programs");

    for (const char* id : { "LS/Halls1/01 Large Hall", "LS/Rooms1/27 Small Room", "LS/Nonlin/01 Nonlin A", "LS/Halls1/21 Vienna Hall" })
    {
        const auto* p = lib.find (id);
        if (p == nullptr) { fail (String ("missing ") + id); continue; }
        String err;
        auto plain = skyloom::loadProgram (*p, skyloom::Routing::TrueStereo, rate, err, false);
        auto mixed = skyloom::loadProgram (*p, skyloom::Routing::TrueStereo, rate, err, false, shared.levelsFor (*p));
        const auto* lv = shared.levelsFor (*p);
        const double a = sourceC80 (*plain), b = sourceC80 (*mixed);
        std::cout << "  " << id << ": head " << lv->headDb << " tail " << lv->tailDb << " dB, C80 " << String (a, 1) << " -> " << String (b, 1) << " dB" << std::endl;
        const double expect = lv->headDb - lv->tailDb;
        if (expect <= -3.0 && ! (b < a - 2.0)) fail (String (id) + ": a quieter head did not lower C80");
        if (expect >= 3.0 && ! (b > a + 2.0)) fail (String (id) + ": a quieter tail did not raise C80");
        if (std::abs (expect) < 0.5 && std::abs (b - a) > 0.1) fail (String (id) + ": equal levels changed the sound");
    }

    const String probe = "LS/Halls1/01 Large Hall";
    proc.setCurrentProgram (lib.indexOf (probe));
    settle (proc, block, rate);
    Thread::sleep (300);
    settle (proc, block, rate);
    String err;
    const auto* p = lib.find (probe);
    const double plain = sourceC80 (*skyloom::loadProgram (*p, skyloom::Routing::TrueStereo, rate, err, false));
    const double played = builtC80 (proc);
    std::cout << probe << " as played: C80 " << String (played, 1) << " dB (without the levels " << String (plain, 1) << " dB)" << std::endl;
    if (! (played < plain - 3.0)) fail ("the plugin does not play the built-in levels");

    std::unique_ptr<skyloom::SkyloomEditor> ed (dynamic_cast<skyloom::SkyloomEditor*> (proc.createEditor()));
    auto& gui = ed->getGui();
    outDir.createDirectory();
    double clock = 100.0;
    auto pump = [&] {
        ambience::GuiInput in;
        in.mouseX = 5; in.mouseY = 5; in.now = clock;
        clock += 0.05;
        gui.update (in);
        ed->tick();
    };
    auto shot = [&] (const String& name) {
        pump();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        auto file = outDir.getChildFile (name + ".png");
        file.deleteFile();
        FileOutputStream os (file);
        PNGImageFormat().writeImageToStream (img, os);
        std::cout << "wrote " << file.getFullPathName() << std::endl;
    };
    auto press = [&] (double x, double y, bool right) {
        ambience::GuiInput in;
        in.mouseX = x; in.mouseY = y; in.now = clock;
        gui.update (in);
        clock += 0.05; in.now = clock;
        if (right) in.right = true; else in.left = true;
        gui.update (in);
        in.left = in.right = false; clock += 0.05; in.now = clock;
        gui.update (in);
        clock += 1.0;
        ed->tick();
    };
    shot ("pill-ls");
    press (892, 28, true);
    if (! gui.setupShown()) fail ("right-click on the pill did not open the panel");
    if (ed->setupState().levelsCount != 221) fail ("the panel does not show the levels");
    shot ("setup-installed");
    press (814, 444, false);
    if (gui.setupShown()) fail ("close did not close the panel");
    if (! proc.usingCaptures()) fail ("right-click switched the library");
    std::cout << (failures == 0 ? "levels checks passed" : "levels checks failed") << std::endl;
    return failures;
}

int cmdImport (const File& outDir, const File& archive, double rate, int block)
{
    MessageManager::getInstance();
    int failures = 0;
    auto fail = [&] (const String& m) { ++failures; std::cout << "FAIL " << m << std::endl; };
    skyloom::SkyloomProcessor proc;
    proc.setPlayConfigDetails (2, 2, rate, block);
    proc.prepareToPlay (rate, block);
    settle (proc, block, rate);
    auto& shared = proc.getShared();
    std::cout << "install folder " << skyloom::CapturesInstaller::installFolder().getFullPathName() << std::endl;
    if (shared.hasCaptures()) { std::cout << "FAIL captures already found: run with SKYLOOM7_LS pointing nowhere" << std::endl; return 1; }
    std::cout << "found archive " << skyloom::CapturesInstaller::findArchive().getFullPathName() << std::endl;

    std::unique_ptr<skyloom::SkyloomEditor> ed (dynamic_cast<skyloom::SkyloomEditor*> (proc.createEditor()));
    auto& gui = ed->getGui();
    outDir.createDirectory();
    double clock = 100.0;
    auto feed = [&] (int blocks) {
        AudioBuffer<float> b (2, block);
        MidiBuffer m;
        for (int i = 0; i < blocks; ++i) { b.clear(); proc.processBlock (b, m); }
    };
    auto pump = [&] {
        ambience::GuiInput in;
        in.mouseX = 5; in.mouseY = 5; in.now = clock;
        clock += 0.05;
        gui.update (in);
        ed->tick();
    };
    auto shot = [&] (const String& name) {
        pump();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        auto file = outDir.getChildFile (name + ".png");
        file.deleteFile();
        FileOutputStream os (file);
        PNGImageFormat().writeImageToStream (img, os);
        std::cout << "wrote " << file.getFullPathName() << std::endl;
    };
    auto click = [&] (double x, double y) {
        ambience::GuiInput in;
        in.mouseX = x; in.mouseY = y; in.now = clock;
        gui.update (in);
        in.left = true; clock += 0.05; in.now = clock;
        gui.update (in);
        in.left = false; clock += 0.05; in.now = clock;
        gui.update (in);
        clock += 1.0;
        ed->tick();
    };
    auto& inst = shared.getInstaller();
    auto waitFor = [&] (std::function<bool()> cond, double seconds) {
        const auto t0 = Time::getMillisecondCounterHiRes();
        while (! cond() && Time::getMillisecondCounterHiRes() - t0 < seconds * 1000.0) { Thread::sleep (50); pump(); feed (2); }
        return cond();
    };

    shot ("pill-offer");
    click (892, 28);
    if (! gui.setupShown()) fail ("the pill did not open the setup");
    shot ("setup-idle");

    const auto junk = outDir.getChildFile ("junk.zip");
    {
        ZipFile::Builder zb;
        const auto note = outDir.getChildFile ("note.txt");
        note.replaceWithText ("not captures");
        zb.addFile (note, 9, "note.txt");
        junk.deleteFile();
        FileOutputStream os (junk);
        zb.writeToStream (os, nullptr);
    }
    ed->addFromFile (junk);
    waitFor ([&] { return ! inst.isBusy(); }, 30);
    std::cout << "junk archive: " << inst.getMessage() << std::endl;
    if (inst.getPhase() != skyloom::CapturesInstaller::Phase::Failed) fail ("a junk archive was not refused");
    shot ("setup-junk");

    ed->addFromFile (outDir);
    std::cout << "wrong folder: " << ed->setupState().message << std::endl;
    if (ed->setupState().phase != ambience::SetupState::kFailed) fail ("a wrong folder was not refused");

    if (! archive.existsAsFile()) { std::cout << "no archive to add: " << archive.getFullPathName() << std::endl; return failures; }
    ed->addFromFile (archive);
    const auto t0 = Time::getMillisecondCounterHiRes();
    waitFor ([&] { return inst.getDone() >= 300; }, 300);
    std::cout << "unpacking: " << inst.getDone() << " of " << inst.getTotal() << " after " << (Time::getMillisecondCounterHiRes() - t0) / 1000.0 << " s" << std::endl;
    shot ("setup-unpacking");
    click (5, 5);
    shot ("pill-unpacking");
    click (892, 28);
    click (709, 444);
    waitFor ([&] { return ! inst.isBusy(); }, 60);
    std::cout << "after cancel: " << inst.getMessage() << ", temp left: " << (int) skyloom::CapturesInstaller::installFolder().getChildFile (".ls-unpacking").exists() << std::endl;
    if (inst.getMessage() != "Cancelled.") fail ("cancel did not stop the unpacking");
    if (skyloom::CapturesInstaller::installFolder().getChildFile (".ls-unpacking").exists()) fail ("cancel left the partial files");
    shot ("setup-cancelled");

    ed->addFromFile (archive);
    const auto t1 = Time::getMillisecondCounterHiRes();
    if (! waitFor ([&] { return ! inst.isBusy(); }, 900)) fail ("unpacking did not finish");
    std::cout << "unpacked in " << (Time::getMillisecondCounterHiRes() - t1) / 1000.0 << " s: " << inst.getMessage() << " -> " << inst.getResult().getFullPathName() << std::endl;
    waitFor ([&] { return proc.usingCaptures(); }, 5);
    settle (proc, block, rate);
    pump();
    std::cout << "captures " << (int) shared.hasCaptures() << ", using " << (int) proc.usingCaptures() << ", " << proc.getNumPrograms() << " programs, " << proc.getPresetId() << std::endl;
    if (! shared.hasCaptures() || ! proc.usingCaptures() || proc.getNumPrograms() != 221) fail ("the captures were not added");
    shot ("setup-done");
    click (814, 444);
    if (gui.setupShown()) fail ("close did not close the setup");
    shot ("after-import");

    skyloom::SkyloomProcessor other;
    std::cout << "a new instance: using " << (int) other.usingCaptures() << ", " << other.getNumPrograms() << " programs" << std::endl;
    std::cout << (failures == 0 ? "import checks passed" : "import checks failed") << std::endl;
    return failures;
}

int cmdGui (const File& outDir, double rate, int block, int theme, float shotScale)
{
    MessageManager::getInstance();
    int failures = 0;
    auto fail = [&] (const String& m) { ++failures; std::cout << "FAIL " << m << std::endl; };
    skyloom::SkyloomProcessor proc;
    proc.setPlayConfigDetails (2, 2, rate, block);
    proc.prepareToPlay (rate, block);
    settle (proc, block, rate);
    auto value = [&] (const char* id) { auto* p = proc.getAPVTS().getParameter (id); return p->convertFrom0to1 (p->getValue()); };
    auto noise = [&] (int blocks) {
        AudioBuffer<float> b (2, block);
        MidiBuffer m;
        Random r (1);
        for (int i = 0; i < blocks; ++i)
        {
            for (int c = 0; c < 2; ++c)
                for (int s = 0; s < block; ++s) b.setSample (c, s, 0.3f * (r.nextFloat() * 2.0f - 1.0f));
            proc.processBlock (b, m);
        }
    };
    setParam (proc, skyloom::SkyID::vlfLevel, 0.0f);
    noise (40);
    std::unique_ptr<skyloom::SkyloomEditor> ed (dynamic_cast<skyloom::SkyloomEditor*> (proc.createEditor()));
    if (ed == nullptr) { std::cout << "FAIL no editor" << std::endl; return 1; }
    ed->tick();
    outDir.createDirectory();
    auto& gui = ed->getGui();
    if (theme > 0) gui.setTheme (theme);
    auto shot = [&] (const String& name) {
        noise (4);
        ed->tick();
        auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, shotScale);
        auto file = outDir.getChildFile (name + ".png");
        file.deleteFile();
        FileOutputStream os (file);
        PNGImageFormat().writeImageToStream (img, os);
        std::cout << "wrote " << file.getFullPathName() << " " << img.getWidth() << "x" << img.getHeight() << std::endl;
    };
    double clock = 100.0;
    auto click = [&] (double x, double y, int times = 1) {
        for (int i = 0; i < times; ++i)
        {
            ambience::GuiInput in;
            in.mouseX = x; in.mouseY = y; in.now = clock;
            gui.update (in);
            in.left = true; clock += 0.05; in.now = clock;
            gui.update (in);
            in.left = false; clock += 0.05; in.now = clock;
            gui.update (in);
        }
        clock += 1.0;
        ed->tick();
    };
    shot ("collapsed");
    for (int t = ambience::HexGui::kFlow ? 1 : 0; t <= 9; ++t)
    {
        gui.devShow (true, t);
        shot ("tab" + String (t));
    }
    gui.devShow (false, 1);
    ed->setSize (gui.designWidth(), gui.designHeight());

    for (const auto& sset : { AudioChannelSet::create7point1point4(), AudioChannelSet::create5point1() })
    {
        const String tag = sset.size() == 12 ? "" : "-51";
        skyloom::SkyloomProcessor sp;
        AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (sset);
        layout.inputBuses.add (AudioChannelSet::disabled());
        layout.outputBuses.add (sset);
        sp.setBusesLayout (layout);
        sp.setRateAndBufferSizeDetails (rate, block);
        sp.prepareToPlay (rate, block);
        settle (sp, block, rate);
        auto feed = [&] (int blocks) {
            AudioBuffer<float> b (sset.size(), block);
            MidiBuffer m;
            Random r (2);
            for (int i = 0; i < blocks; ++i)
            {
                for (int c = 0; c < sset.size(); ++c)
                    for (int s = 0; s < block; ++s) b.setSample (c, s, (c == 3 ? 0.0f : 0.3f / (1 + c)) * (r.nextFloat() * 2.0f - 1.0f));
                sp.processBlock (b, m);
            }
        };
        feed (40);
        std::unique_ptr<skyloom::SkyloomEditor> se (dynamic_cast<skyloom::SkyloomEditor*> (sp.createEditor()));
        auto& sg = se->getGui();
        if (theme > 0) sg.setTheme (theme);
        auto sshot = [&] (const String& name) {
            feed (4);
            se->tick();
            se->setSize (sg.designWidth(), sg.designHeight());
            auto img = se->createComponentSnapshot (se->getLocalBounds(), true, shotScale);
            auto file = outDir.getChildFile (name + ".png");
            file.deleteFile();
            FileOutputStream os (file);
            PNGImageFormat().writeImageToStream (img, os);
            std::cout << "wrote " << file.getFullPathName() << std::endl;
        };
        se->tick();
        for (int v = 0; v < 5; ++v)
        {
            sg.devMeterView (v);
            sshot ("surround-view" + String (v) + tag);
        }
        sg.devShow (true, 8);
        sshot ("surround-tab" + tag);
        sg.devShow (false, 1);
        sg.devMeterView (2);
        se->tick();
        std::cout << "surround view: rows " << sp.rowMask.load() << ", channels " << sp.outputChannels.load() << std::endl;
        if (sset.size() == 12 && sp.rowMask.load() != 0b111011) fail ("7.1.4 row mask");
    }

    if (ambience::HexGui::kFlow)
    {
        const double x0 = 542.5 + 18, x1 = 777.75 - 18;
        click (x0 + 0.75 * (x1 - x0), 410);
        const float outDb = value (ParamID::gain);
        click (x0 + 0.75 * (x1 - x0), 410, 2);
        std::cout << "output slider at 75 %: " << outDb << " dB, double-click -> " << value (ParamID::gain) << " dB" << std::endl;
        if (std::abs (outDb - 3.0f) > 0.3f) fail ("output slider mapping");
        if (value (ParamID::gain) != 0.0f) fail ("output slider double-click reset");
        const double sx0 = 24 + 18, sx1 = 259.25 - 18;
        click (sx0 + 0.25 * (sx1 - sx0), 410);
        std::cout << "early/late slider at 25 %: early " << value (ParamID::early) << " dB, late " << value (ParamID::late) << " dB, text "
                  << ed->valueText (37, ed->param (37)) << std::endl;
        if (std::abs (value (ParamID::late) + 12.0f) > 0.2f || value (ParamID::early) != 0.0f) fail ("early/late slider mapping");
        click (sx0 + 0.5 * (sx1 - sx0), 410, 2);
        if (value (ParamID::late) != 0.0f || value (ParamID::early) != 0.0f) fail ("early/late double-click reset");
        const bool kept = proc.getShared().isKept (ParamGroup::Output);
        click (704, 266);
        if (proc.getShared().isKept (ParamGroup::Output) == kept) fail ("lock did not toggle the kept Output group");
        click (704, 266);
        std::cout << "lock toggles Output group, now kept = " << (int) proc.getShared().isKept (ParamGroup::Output) << std::endl;
        const int before = proc.getCurrentProgram();
        click (805, 30);
        const int after = proc.getCurrentProgram();
        std::cout << "next program: " << before << " -> " << after << " (" << proc.getProgramName (after) << ")" << std::endl;
        if (after == before) fail ("next program arrow");
        settle (proc, block, rate);
        setParam (proc, ParamID::decay, 5.0f);
        const double dcx = (283.25 + 518.5) / 2;
        click (dcx, 196, 2);
        std::cout << "decay double-click: " << value (ParamID::decay) << " s, native " << proc.getStatus().nativeRT << std::endl;
        if (std::abs (value (ParamID::decay) - proc.getStatus().nativeRT) > 0.05f) fail ("decay double-click to native");
        if (proc.getShared().hasCaptures())
        {
            const auto name = proc.library().find (proc.getPresetId())->name;
            const bool was = proc.usingCaptures();
            click (892, 28);
            settle (proc, block, rate);
            ed->tick();
            const auto* now = proc.library().find (proc.getPresetId());
            std::cout << "library pill: " << (was ? "LS" : "Samplicity") << " -> " << (proc.usingCaptures() ? "LS" : "Samplicity") << ", "
                      << proc.getNumPrograms() << " programs, now " << (now != nullptr ? now->id : String ("none")) << " (was " << name << ")" << std::endl;
            if (proc.usingCaptures() == was) fail ("library pill did not switch");
            if (now == nullptr || now->name != name) fail ("library pill did not keep the program");
            shot (proc.usingCaptures() ? "pill-ls" : "pill-samplicity");
            MemoryBlock state;
            proc.getStateInformation (state);
            click (892, 28);
            settle (proc, block, rate);
            proc.setStateInformation (state.getData(), (int) state.getSize());
            settle (proc, block, rate);
            ed->tick();
            if (proc.usingCaptures() == was) fail ("the library choice is not kept in the state");
            click (892, 28);
            settle (proc, block, rate);
            ed->tick();
            if (proc.usingCaptures() != was) fail ("library pill did not switch back");
        }
        gui.devShow (true, 6);
        ed->setSize (gui.designWidth(), gui.designHeight());
        shot ("tab6-before");
        setParam (proc, ParamID::decay, 2.6f);
        setParam (proc, skyloom::SkyID::eqOn, 1.0f);
        setParam (proc, skyloom::SkyID::eqLoCutOn, 1.0f);
        setParam (proc, skyloom::SkyID::eqLoCutFreq, 80.0f);
        setParam (proc, skyloom::SkyID::eqLowOn, 1.0f);
        setParam (proc, skyloom::SkyID::eqLowShelf, 1.0f);
        setParam (proc, skyloom::SkyID::eqLowGain, -3.0f);
        setParam (proc, skyloom::SkyID::eqHighOn, 1.0f);
        setParam (proc, skyloom::SkyID::eqHighShelf, 1.0f);
        setParam (proc, skyloom::SkyID::eqHighGain, -4.5f);
        setParam (proc, skyloom::SkyID::eqHighFreq, 6000.0f);
        setParam (proc, skyloom::SkyID::eqMidOn, 1.0f);
        setParam (proc, skyloom::SkyID::eqMidFreq, 2500.0f);
        setParam (proc, skyloom::SkyID::eqMidGain, -2.0f);
        setParam (proc, skyloom::SkyID::eqMidQ, 1.2f);
        setParam (proc, skyloom::SkyID::eqHiCutOn, 1.0f);
        setParam (proc, skyloom::SkyID::eqHiCutFreq, 14000.0f);
        settle (proc, block, rate);
        gui.devShow (true, 9);
        ed->setSize (gui.designWidth(), gui.designHeight());
        shot ("readme");
        if (theme == 0)
        {
            proc.selectPreset ("Rooms/Studio A", true);
            settle (proc, block, rate);
            gui.devShow (false, 1);
            ed->setSize (gui.designWidth(), gui.designHeight());
            shot ("auto-rooms");
        }
    }
    std::cout << (failures == 0 ? "gui checks passed" : "gui checks FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
}

int cmdSurround (double rate, int block)
{
    MessageManager::getInstance();
    int failures = 0;
    auto fail = [&] (const String& m) { ++failures; std::cout << "FAIL " << m << std::endl; };
    using Set = AudioChannelSet;

    {
        skyloom::SkyloomProcessor proc;
        proc.setPlayConfigDetails (2, 2, rate, block);
        proc.prepareToPlay (rate, block);
        settle (proc, block, rate);
        auto ir = proc.getCurrentIR();
        auto d = concert7::decorrelateIR (*ir, 0x5eed0000LL + 7919LL);
        double worstLevel = 0, worstCorr = 0;
        for (int c = 0; c < 4; ++c)
        {
            const auto& a = ir->ch[(size_t) c];
            const auto& b = d->ch[(size_t) c];
            double ea = 0, eb = 0, ab = 0;
            for (size_t i = 0; i < a.size(); ++i) { ea += (double) a[i] * a[i]; eb += (double) b[i] * b[i]; ab += (double) a[i] * b[i]; }
            worstLevel = std::max (worstLevel, std::abs (10.0 * std::log10 (eb / ea)));
            worstCorr = std::max (worstCorr, std::abs (ab / std::sqrt (ea * eb)));
            const size_t split = (size_t) (ir->splitSeconds * ir->sampleRate);
            std::vector<float> va (a.begin(), a.end()), vb (b.begin(), b.end());
            if (c == 0)
                std::cout << "decorrelated path 0: early " << String (energyDb (vb, 0, split) - energyDb (va, 0, split), 2) << " dB, late "
                          << String (energyDb (vb, split, vb.size()) - energyDb (va, split, va.size()), 2) << " dB vs original" << std::endl;
        }
        std::cout << "decorrelated response: level within " << String (worstLevel, 2) << " dB, correlation with original at most "
                  << String (worstCorr, 3) << std::endl;
        if (worstLevel > 1.0) fail ("decorrelated level");
        if (worstCorr > 0.1) fail ("decorrelated correlation");
    }

    struct Case { const char* name; Set in, out; };
    const std::vector<Case> cases { { "stereo -> 5.1", Set::stereo(), Set::create5point1() },
                                    { "5.1 -> 5.1", Set::create5point1(), Set::create5point1() },
                                    { "mono -> 5.1", Set::mono(), Set::create5point1() },
                                    { "7.1.4 -> 7.1.4", Set::create7point1point4(), Set::create7point1point4() } };
    for (const auto& cs : cases)
    {
        skyloom::SkyloomProcessor proc;
        AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (cs.in);
        layout.inputBuses.add (Set::disabled());
        layout.outputBuses.add (cs.out);
        if (! proc.setBusesLayout (layout)) { fail (String (cs.name) + " layout refused"); continue; }
        const int nIn = cs.in.size(), nOut = cs.out.size();
        proc.setRateAndBufferSizeDetails (rate, block);
        std::cout << cs.name << ": bus " << proc.getBus (true, 0)->getCurrentLayout().getDescription() << " -> "
                  << proc.getBus (false, 0)->getCurrentLayout().getDescription() << std::endl;
        proc.prepareToPlay (rate, block);
        std::cout << "  planes " << proc.numPlanes() << std::endl;
        settle (proc, block, rate);
        setParam (proc, ParamID::mix, 100.0f);
        settle (proc, block, rate);
        const int lfe = cs.out.getChannelIndexForType (Set::ChannelType::LFE);
        auto render = [&] (int inCh, double seconds) {
            const int total = (int) (seconds * rate) / block * block;
            std::vector<std::vector<float>> out ((size_t) nOut, std::vector<float> ((size_t) total));
            AudioBuffer<float> buf (std::max (nIn, nOut), block);
            MidiBuffer midi;
            for (int pos = 0; pos < total; pos += block)
            {
                buf.clear();
                if (pos == 0 && inCh >= 0) buf.setSample (inCh, 0, 1.0f);
                proc.processBlock (buf, midi);
                for (int c = 0; c < nOut; ++c)
                    std::copy (buf.getReadPointer (c), buf.getReadPointer (c) + block, out[(size_t) c].begin() + pos);
            }
            return out;
        };
        const int src = 0;
        auto out = render (src, 3.0);
        String levels;
        double eFront = 0;
        for (int c = 0; c < nOut; ++c)
        {
            const double e = energyDb (out[(size_t) c], 0, out[(size_t) c].size());
            if (c == src) eFront = e;
            levels << Set::getAbbreviatedChannelTypeName (cs.out.getTypeOfChannel (c)) << " " << String (e, 1) << "  ";
            if (c != lfe && e < -60.0) fail (String (cs.name) + " channel " + String (c) + " silent");
            if (c == lfe && e > -200.0) fail (String (cs.name) + " LFE got reverb");
        }
        std::cout << cs.name << ", impulse into ch 0 (mode Full): " << levels << std::endl;
        double worst = 0;
        String worstPair;
        std::vector<double> sum (out[0].size(), 0.0);
        double powerSum = 0;
        for (int a = 0; a < nOut; ++a)
        {
            if (a == lfe) continue;
            for (size_t i = 0; i < sum.size(); ++i) sum[i] += out[(size_t) a][i];
            for (size_t i = 0; i < sum.size(); ++i) powerSum += (double) out[(size_t) a][i] * out[(size_t) a][i];
            for (int b = a + 1; b < nOut; ++b)
            {
                if (b == lfe) continue;
                double ea = 0, eb = 0, ab = 0;
                const size_t from = (size_t) (0.1 * rate);
                for (size_t i = from; i < out[0].size(); ++i)
                {
                    ea += (double) out[(size_t) a][i] * out[(size_t) a][i];
                    eb += (double) out[(size_t) b][i] * out[(size_t) b][i];
                    ab += (double) out[(size_t) a][i] * out[(size_t) b][i];
                }
                const double r = std::abs (ab / std::sqrt (std::max (1e-30, ea * eb)));
                if (r > worst) { worst = r; worstPair = String (a) + "/" + String (b); }
            }
        }
        double sumE = 0;
        for (double v : sum) sumE += v * v;
        const double fold = 10.0 * std::log10 (sumE / powerSum);
        std::cout << "  tail correlation between channels at most " << String (worst, 3) << " (" << worstPair << "), fold-down to mono "
                  << String (fold, 2) << " dB vs power sum" << std::endl;
        if (worst > 0.35) fail (String (cs.name) + " channels correlated");
        if (std::abs (fold) > 2.0) fail (String (cs.name) + " fold-down gain");

        setParam (proc, skyloom::SurID::mode, (float) skyloom::kSurPlanes);
        settle (proc, block, rate);
        out = render (src, 2.0);
        String planesLevels;
        int leaked = 0;
        for (int c = 0; c < nOut; ++c)
        {
            const double e = energyDb (out[(size_t) c], 0, out[(size_t) c].size());
            planesLevels << String (e, 0) << " ";
            const int partner = cs.out.getChannelIndexForType (Set::ChannelType::right);
            if (c != src && c != partner && e > -120.0) ++leaked;
        }
        std::cout << "  mode Planes: " << planesLevels << "(" << leaked << " channels outside the front pair)" << std::endl;
        if (leaked > 0 && cs.in.size() > 1) fail (String (cs.name) + " Planes mode leaked");
        setParam (proc, skyloom::SurID::mode, 0.0f);

        if (lfe >= 0 && cs.in.getChannelIndexForType (Set::ChannelType::LFE) >= 0)
        {
            const int lfeIn = cs.in.getChannelIndexForType (Set::ChannelType::LFE);
            proc.prepareToPlay (rate, block);
            settle (proc, block, rate);
            out = render (lfeIn, 0.5);
            double other = -400;
            for (int c = 0; c < nOut; ++c)
                if (c != lfe) other = std::max (other, energyDb (out[(size_t) c], 0, out[(size_t) c].size()));
            std::cout << "  LFE impulse: LFE out " << String (out[(size_t) lfe][0], 4) << ", loudest other channel " << String (other, 1) << " dB" << std::endl;
            if (std::abs (out[(size_t) lfe][0] - 1.0f) > 1e-6f || other > -200.0) fail (String (cs.name) + " LFE not passed through");
        }

        {
            AudioBuffer<float> buf (std::max (nIn, nOut), block);
            MidiBuffer midi;
            Random rng (5);
            const int blocks = (int) (10.0 * rate) / block;
            const auto t0 = std::chrono::steady_clock::now();
            for (int b = 0; b < blocks; ++b)
            {
                for (int c = 0; c < nIn; ++c)
                    for (int i = 0; i < block; ++i) buf.setSample (c, i, 0.1f * (rng.nextFloat() - 0.5f));
                for (int c = nIn; c < buf.getNumChannels(); ++c) buf.clear (c, 0, block);
                proc.processBlock (buf, midi);
            }
            std::cout << "  CPU " << String (100.0 * seconds (t0) / 10.0, 2) << " % of real time on the audio thread, "
                      << proc.numPlanes() << " planes" << std::endl;
        }
    }
    std::cout << (failures == 0 ? "surround checks passed" : String (failures) + " failures") << std::endl;
    return failures == 0 ? 0 : 1;
}

int cmdSurAll (double rate, int block, bool quick)
{
    MessageManager::getInstance();
    int failures = 0;
    auto fail = [&] (const String& m) { ++failures; std::cout << "FAIL " << m << std::endl; };
    using Set = AudioChannelSet;
    auto make = [&] (std::unique_ptr<skyloom::SkyloomProcessor>& proc, const Set& in, const Set& out, double sr) {
        proc = std::make_unique<skyloom::SkyloomProcessor>();
        AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (in);
        layout.inputBuses.add (Set::disabled());
        layout.outputBuses.add (out);
        if (! proc->setBusesLayout (layout)) return false;
        proc->setRateAndBufferSizeDetails (sr, block);
        proc->prepareToPlay (sr, block);
        settle (*proc, block, sr);
        return true;
    };
    auto render = [&] (skyloom::SkyloomProcessor& proc, int nCh, double sr, double seconds, int inCh) {
        const int total = (int) (seconds * sr) / block * block;
        std::vector<std::vector<float>> out ((size_t) nCh, std::vector<float> ((size_t) total));
        AudioBuffer<float> buf (nCh, block);
        MidiBuffer midi;
        for (int pos = 0; pos < total; pos += block)
        {
            buf.clear();
            if (pos == 0) buf.setSample (inCh, 0, 1.0f);
            proc.processBlock (buf, midi);
            for (int c = 0; c < nCh; ++c)
                std::copy (buf.getReadPointer (c), buf.getReadPointer (c) + block, out[(size_t) c].begin() + pos);
        }
        return out;
    };
    struct Stat { double minDb = 1e9, spread = 0; String minName, spreadName; int bad = 0; };
    auto judge = [&] (const std::vector<std::vector<float>>& out, int lfe, const String& name, Stat& st) {
        double lo = 1e9, hi = -1e9;
        for (int c = 0; c < (int) out.size(); ++c)
        {
            bool finite = true;
            for (float v : out[(size_t) c]) finite = finite && std::isfinite (v);
            if (! finite) { ++st.bad; fail (name + " channel " + String (c) + " not finite"); continue; }
            if (c == lfe) continue;
            const double e = energyDb (out[(size_t) c], 0, out[(size_t) c].size());
            lo = std::min (lo, e);
            hi = std::max (hi, e);
        }
        if (lo < -60.0) { ++st.bad; fail (name + " a speaker is silent (" + String (lo, 1) + " dB)"); }
        if (lo < st.minDb) { st.minDb = lo; st.minName = name; }
        if (hi - lo > st.spread) { st.spread = hi - lo; st.spreadName = name; }
    };

    {
        std::unique_ptr<skyloom::SkyloomProcessor> proc;
        const auto set = Set::create5point1();
        if (! make (proc, set, set, rate)) { fail ("5.1 refused"); return 1; }
        setParam (*proc, ParamID::mix, 100.0f);
        const int lfe = set.getChannelIndexForType (Set::ChannelType::LFE);
        const auto& programs = proc->library().getPrograms();
        Stat st;
        double worstBuild = 0, sumBuild = 0;
        String slowName;
        int n = 0;
        for (int i = 0; i < (int) programs.size(); i += quick ? 9 : 1)
        {
            const auto t0 = std::chrono::steady_clock::now();
            proc->setCurrentProgram (i);
            proc->waitUntilIdle (60000);
            const double bt = seconds (t0);
            settle (*proc, block, rate);
            setParam (*proc, ParamID::mix, 100.0f);
            settle (*proc, block, rate);
            const String name = programs[(size_t) i].id;
            if (bt > worstBuild) { worstBuild = bt; slowName = name; }
            sumBuild += bt;
            ++n;
            judge (render (*proc, set.size(), rate, 1.0, 0), lfe, name, st);
        }
        std::cout << "5.1, " << n << " programs, impulse into L: quietest speaker " << String (st.minDb, 1) << " dB (" << st.minName
                  << "), widest speaker spread " << String (st.spread, 1) << " dB (" << st.spreadName << "), " << st.bad << " bad" << std::endl;
        std::cout << "  program change incl. 2 decorrelated responses: mean " << String (sumBuild / std::max (1, n), 2) << " s, slowest "
                  << String (worstBuild, 2) << " s (" << slowName << ")" << std::endl;
        if (worstBuild > 10.0) fail ("5.1 program change too slow");

        Stat ms;
        setParam (*proc, skyloom::SkyID::input, 1.0f);
        for (int i = 0; i < (int) programs.size(); i += quick ? 27 : 9)
        {
            proc->setCurrentProgram (i);
            settle (*proc, block, rate);
            setParam (*proc, ParamID::mix, 100.0f);
            settle (*proc, block, rate);
            judge (render (*proc, set.size(), rate, 1.0, 0), lfe, programs[(size_t) i].id + " ms", ms);
        }
        setParam (*proc, skyloom::SkyID::input, 0.0f);
        std::cout << "  Mono to Stereo capture, every 9th program: quietest speaker " << String (ms.minDb, 1) << " dB, " << ms.bad << " bad" << std::endl;

        proc->selectPreset (largeHallId (*proc), true);
        settle (*proc, block, rate);
        setParam (*proc, ParamID::mix, 100.0f);
        const auto names = skyloom::surroundModeNames();
        for (int m = 0; m < skyloom::kNumSurroundModes; ++m)
        {
            setParam (*proc, skyloom::SurID::mode, (float) m);
            settle (*proc, block, rate);
            auto out = render (*proc, set.size(), rate, 1.5, 0);
            String levels;
            bool finite = true;
            for (int c = 0; c < set.size(); ++c)
            {
                for (float v : out[(size_t) c]) finite = finite && std::isfinite (v);
                levels << String (energyDb (out[(size_t) c], 0, out[(size_t) c].size()), 0) << " ";
            }
            std::cout << "  " << names[m].paddedRight (' ', 26) << levels << std::endl;
            if (! finite) fail (names[m] + " not finite");
        }
        setParam (*proc, skyloom::SurID::mode, 0.0f);
        for (bool flip : { false, true })
            for (bool toCentre : { false, true })
            {
                setParam (*proc, skyloom::SurID::flip, flip ? 1.0f : 0.0f);
                setParam (*proc, skyloom::SurID::toCentre, toCentre ? 1.0f : 0.0f);
                settle (*proc, block, rate);
                auto out = render (*proc, set.size(), rate, 1.5, set.getChannelIndexForType (Set::ChannelType::leftSurround));
                const int c = set.getChannelIndexForType (Set::ChannelType::centre);
                std::cout << "  impulse into Ls, flip " << (int) flip << ", feed centre " << (int) toCentre << ": L "
                          << String (energyDb (out[0], 0, out[0].size()), 1) << ", C " << String (energyDb (out[(size_t) c], 0, out[(size_t) c].size()), 1)
                          << ", Ls " << String (energyDb (out[4], 0, out[4].size()), 1) << " dB" << std::endl;
            }
        setParam (*proc, skyloom::SurID::flip, 0.0f);
        setParam (*proc, skyloom::SurID::toCentre, 1.0f);

        const auto sl = skyloom::makeSurroundLayout (set, set);
        for (int ch : { 0, 4 })
        {
            const int r = skyloom::outputRow (sl, ch, false);
            setParam (*proc, skyloom::SurID::trim[r], -24.0f);
            settle (*proc, block, rate);
            auto out = render (*proc, set.size(), rate, 1.0, 0);
            const double e = energyDb (out[(size_t) ch], 0, out[(size_t) ch].size());
            std::cout << "  trim " << skyloom::surroundRowName (r) << " Off: that speaker " << String (e, 1) << " dB" << std::endl;
            if (e > -30.0) fail ("trim Off leaves reverb");
            setParam (*proc, skyloom::SurID::trim[r], 0.0f);
        }
    }

    struct Mode { const char* name; double sr; bool lowCpu, half; Set set; };
    const std::vector<Mode> modes { { "5.1 44.1 k", 44100, false, false, Set::create5point1() },
                                    { "5.1 96 k", 96000, false, false, Set::create5point1() },
                                    { "5.1 96 k half rate", 96000, false, true, Set::create5point1() },
                                    { "5.1 low cpu", rate, true, false, Set::create5point1() },
                                    { "7.1.4 low cpu", rate, true, false, Set::create7point1point4() },
                                    { "7.1.4 96 k half rate", 96000, false, true, Set::create7point1point4() },
                                    { "quad", rate, false, false, Set::quadraphonic() },
                                    { "LCR", rate, false, false, Set::createLCR() },
                                    { "9.1.6", rate, false, false, Set::create9point1point6() } };
    for (const auto& md : modes)
    {
        std::unique_ptr<skyloom::SkyloomProcessor> proc;
        if (! make (proc, Set::stereo(), md.set, md.sr)) { fail (String (md.name) + " refused"); continue; }
        proc->setLowCpu (md.lowCpu);
        proc->setUnderSampling (md.half);
        MessageManager::getInstance()->runDispatchLoopUntil (50);
        proc->prepareToPlay (md.sr, block);
        settle (*proc, block, md.sr);
        setParam (*proc, ParamID::mix, 100.0f);
        settle (*proc, block, md.sr);
        Stat st;
        const int lfe = md.set.getChannelIndexForType (Set::ChannelType::LFE);
        judge (render (*proc, md.set.size(), md.sr, 1.5, 0), lfe, md.name, st);
        AudioBuffer<float> buf (md.set.size(), block);
        MidiBuffer midi;
        Random rng (3);
        const int blocks = (int) (10.0 * md.sr) / block;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < blocks; ++b)
        {
            buf.clear();
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < block; ++i) buf.setSample (c, i, 0.1f * (rng.nextFloat() - 0.5f));
            proc->processBlock (buf, midi);
        }
        std::cout << String (md.name).paddedRight (' ', 22) << proc->numPlanes() << " planes, quietest speaker " << String (st.minDb, 1)
                  << " dB, spread " << String (st.spread, 1) << " dB, latency " << proc->getLatencySamples() << ", CPU "
                  << String (100.0 * seconds (t0) / 10.0, 2) << " %" << std::endl;
    }
    std::cout << (failures == 0 ? "surround sweep passed" : String (failures) + " failures") << std::endl;
    return failures == 0 ? 0 : 1;
}

int cmdRt (const StringArray& names)
{
    MessageManager::getInstance();
    skyloom::SkyloomProcessor proc;
    const auto& lib = proc.library();
    struct Iso { double edt, t20, t30; };
    auto measure = [] (std::vector<double> e, double sr, size_t onset) {
        const size_t n = e.size();
        double tail = 0;
        const size_t t0 = n - n / 10;
        for (size_t i = t0; i < n; ++i) tail += e[i];
        const double noise = tail / (double) (n - t0);
        std::vector<double> sch (n + 1, 0.0);
        size_t end = n;
        double peak = 0;
        for (size_t i = onset; i < n; ++i) peak = std::max (peak, e[i]);
        const size_t win = (size_t) (0.01 * sr);
        for (size_t i = onset + win; i + win < n; i += win)
        {
            double m = 0;
            for (size_t k = i; k < i + win; ++k) m += e[k];
            m /= (double) win;
            if (m < noise * 3.16) { end = i; break; }
        }
        for (size_t i = end; i-- > onset;) sch[i] = sch[i + 1] + std::max (0.0, e[i] - noise);
        const double s0 = sch[onset];
        auto fit = [&] (double hiDb, double loDb) {
            double sx = 0, sy = 0, sxx = 0, sxy = 0;
            int c = 0;
            for (size_t i = onset; i < end; ++i)
            {
                const double db = 10.0 * std::log10 (std::max (1e-30, sch[i] / s0));
                if (db > hiDb) continue;
                if (db < loDb) break;
                const double t = (double) (i - onset) / sr;
                sx += t; sy += db; sxx += t * t; sxy += t * db; ++c;
            }
            if (c < 10) return std::nan ("");
            const double slope = (c * sxy - sx * sy) / (c * sxx - sx * sx);
            return -60.0 / slope;
        };
        return Iso { fit (0.0, -10.0), fit (-5.0, -25.0), fit (-5.0, -35.0) };
    };
    StringArray list (names);
    const bool all = list.isEmpty();
    if (all) for (const auto& p : lib.getPrograms()) list.add (p.id);
    double worst = 0, sumAbs = 0;
    String worstName;
    int counted = 0;
    for (const auto& want : list)
    {
        const skyloom::Program* prog = nullptr;
        for (const auto& p : lib.getPrograms())
            if (p.id.equalsIgnoreCase (want) || p.name.equalsIgnoreCase (want)) prog = &p;
        if (prog == nullptr) { std::cout << want << ": not found" << std::endl; continue; }
        String err;
        auto src = skyloom::loadProgram (*prog, skyloom::Routing::TrueStereo, 48000.0, err);
        std::array<std::vector<float>, 4> ch;
        double sr = 0;
        skyloom::readProgramFile (prog->trueStereo, ch, sr, skyloom::Routing::TrueStereo, err);
        std::vector<double> broad (ch[0].size(), 0.0);
        for (const auto& c : ch)
            for (size_t i = 0; i < c.size() && i < broad.size(); ++i) broad[i] += (double) c[i] * c[i];
        double pk = 0;
        size_t pkAt = 0;
        for (size_t i = 0; i < broad.size(); ++i) if (broad[i] > pk) { pk = broad[i]; pkAt = i; }
        size_t onset = 0;
        while (onset < pkAt && broad[onset] < pk * 1e-2) ++onset;
        std::cout << prog->id << " (" << sr << " Hz, " << String (ch[0].size() / sr, 2) << " s file): Concert7 native "
                  << String (src ? src->nativeRT : 0.0f, 2) << " s" << std::endl;
        auto b = measure (broad, sr, onset);
        std::cout << "  broadband   EDT " << String (b.edt, 2) << "  T20 " << String (b.t20, 2) << "  T30 " << String (b.t30, 2) << std::endl;
        double mid30 = 0, mid20 = 0, midEdt = 0;
        for (double f : { 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0 })
        {
            std::vector<double> e (broad.size(), 0.0);
            for (const auto& c : ch)
            {
                IIRFilter f1, f2, f3;
                const auto co = IIRCoefficients::makeBandPass (sr, f, 1.414);
                f1.setCoefficients (co); f2.setCoefficients (co); f3.setCoefficients (co);
                for (size_t i = 0; i < c.size() && i < e.size(); ++i)
                {
                    const float y = f3.processSingleSampleRaw (f2.processSingleSampleRaw (f1.processSingleSampleRaw (c[i])));
                    e[i] += (double) y * y;
                }
            }
            auto r = measure (e, sr, onset);
            if (f == 500.0 || f == 1000.0) { mid30 += 0.5 * r.t30; mid20 += 0.5 * r.t20; midEdt += 0.5 * r.edt; }
            std::cout << "  " << String ((int) f).paddedLeft (' ', 5) << " Hz    EDT " << String (r.edt, 2) << "  T20 " << String (r.t20, 2)
                      << "  T30 " << String (r.t30, 2) << std::endl;
        }
        std::cout << "  mid (500 + 1k)  EDT " << String (midEdt, 2) << "  T20 " << String (mid20, 2) << "  T30 " << String (mid30, 2) << std::endl;
        if (src && std::isfinite (mid30) && mid30 > 0)
        {
            const double dev = 100.0 * (src->nativeRT / mid30 - 1.0);
            sumAbs += std::abs (dev);
            ++counted;
            if (std::abs (dev) > std::abs (worst)) { worst = dev; worstName = prog->id; }
        }
    }
    if (counted > 1)
        std::cout << counted << " programs: native vs T30 mid, mean |difference| " << String (sumAbs / counted, 1) << " %, largest "
                  << String (worst, 1) << " % (" << worstName << ")" << std::endl;
    return 0;
}

int cmdGolden (const File& outFile, int block)
{
    MessageManager::getInstance();
    FileOutputStream os (outFile);
    if (! os.openedOk()) { std::cout << "cannot write " << outFile.getFullPathName() << std::endl; return 1; }
    os.setPosition (0);
    os.truncate();
    struct Scene { const char* name; double rate; std::vector<std::pair<const char*, float>> set; bool lowCpu, half; };
    const std::vector<Scene> scenes {
        { "default", 48000, {}, false, false },
        { "decay", 48000, { { ParamID::decay, 4.0f } }, false, false },
        { "late duck vlf gate", 48000, { { ParamID::duckAmount, 12.0f }, { ParamID::duckThreshold, -40.0f }, { skyloom::SkyID::vlfLevel, 0.0f },
                                         { skyloom::SkyID::gateAmount, 50.0f } }, false, false },
        { "wet duck predelay echo", 48000, { { skyloom::SkyID::duckMode, 1.0f }, { ParamID::duckAmount, 12.0f }, { ParamID::predelay, 40.0f },
                                             { ParamID::delayLevel, -10.0f } }, false, false },
        { "hall distance", 48000, { { ParamID::hallOn, 1.0f }, { ParamID::distOn, 1.0f } }, false, false },
        { "mono capture early late", 48000, { { skyloom::SkyID::input, 1.0f }, { ParamID::late, -6.0f }, { skyloom::SkyID::width, 60.0f } }, false, false },
        { "no crossfeed eq", 48000, { { skyloom::SkyID::input, 2.0f }, { skyloom::SkyID::eqOn, 1.0f }, { skyloom::SkyID::eqMidOn, 1.0f },
                                      { skyloom::SkyID::eqMidGain, 6.0f }, { skyloom::SkyID::loShelfGain, 4.0f } }, false, false },
        { "low cpu", 48000, { { ParamID::mix, 60.0f } }, true, false },
        { "half rate", 96000, {}, false, true },
    };
    for (const auto& sc : scenes)
    {
        skyloom::SkyloomProcessor proc;
        proc.setLowCpu (sc.lowCpu);
        proc.setUnderSampling (sc.half);
        proc.setPlayConfigDetails (2, 2, sc.rate, block);
        proc.prepareToPlay (sc.rate, block);
        settle (proc, block, sc.rate);
        for (const auto& [id, v] : sc.set) setParam (proc, id, v);
        settle (proc, block, sc.rate);
        Random rng (1234);
        AudioBuffer<float> buf (2, block);
        MidiBuffer midi;
        const int total = (int) (2.5 * sc.rate) / block;
        double energy = 0;
        for (int b = 0; b < total; ++b)
        {
            buf.clear();
            for (int i = 0; i < block; ++i)
            {
                const int pos = b * block + i;
                if (pos == 0) buf.setSample (0, i, 1.0f);
                if (pos > (int) (0.5 * sc.rate) && pos < (int) (0.7 * sc.rate))
                {
                    buf.setSample (0, i, 0.2f * (rng.nextFloat() - 0.5f));
                    buf.setSample (1, i, 0.2f * (rng.nextFloat() - 0.5f));
                }
            }
            proc.processBlock (buf, midi);
            for (int c = 0; c < 2; ++c)
            {
                os.write (buf.getReadPointer (c), (size_t) block * sizeof (float));
                for (int i = 0; i < block; ++i) energy += (double) buf.getSample (c, i) * buf.getSample (c, i);
            }
        }
        std::cout << sc.name << ": energy " << String (10.0 * std::log10 (energy + 1e-30), 3) << " dB" << std::endl;
    }
    return 0;
}

namespace weavecheck
{
using skyloom::WeaveConvolver;

std::vector<double> fftConvolve (const std::vector<float>& a, const std::vector<float>& b)
{
    size_t n = 1;
    while (n < a.size() + b.size()) n <<= 1;
    audiofft::AudioFFT fft;
    fft.init (n);
    const size_t bins = audiofft::AudioFFT::ComplexSize (n);
    std::vector<float> x (n, 0.0f), y (n, 0.0f), ar (bins), ai (bins), br (bins), bi (bins);
    std::copy (a.begin(), a.end(), x.begin());
    std::copy (b.begin(), b.end(), y.begin());
    fft.fft (x.data(), ar.data(), ai.data());
    fft.fft (y.data(), br.data(), bi.data());
    for (size_t i = 0; i < bins; ++i)
    {
        const float r = ar[i] * br[i] - ai[i] * bi[i], m = ar[i] * bi[i] + ai[i] * br[i];
        ar[i] = r; ai[i] = m;
    }
    fft.ifft (x.data(), ar.data(), ai.data());
    return std::vector<double> (x.begin(), x.begin() + (long) (a.size() + b.size() - 1));
}

double residualDb (const std::vector<float>& outL, const std::vector<float>& outR, const std::vector<double>& refL,
                   const std::vector<double>& refR, size_t len)
{
    double e = 0.0, s = 0.0;
    for (size_t i = 0; i < len; ++i)
    {
        const double a = i < refL.size() ? refL[i] : 0.0, b = i < refR.size() ? refR[i] : 0.0;
        e += (outL[i] - a) * (outL[i] - a) + (outR[i] - b) * (outR[i] - b);
        s += a * a + b * b;
    }
    return 10.0 * std::log10 (std::max (e, 1e-300) / s);
}

int convolverExactness()
{
    const double sr = 48000.0;
    const int K = WeaveClock::kTails, L = (int) (1.5 * sr), N = (int) (3.0 * sr);
    std::mt19937 rng (7);
    std::normal_distribution<float> gauss;
    std::vector<WeaveConvolver::Response> tails ((size_t) K);
    for (auto& t : tails)
        for (auto& c : t)
        {
            c.resize ((size_t) L);
            for (int i = 0; i < L; ++i) c[(size_t) i] = 0.1f * gauss (rng) * std::exp (-3.0f * (float) i / (float) L);
        }
    std::vector<float> x[2];
    for (auto& v : x)
    {
        v.resize ((size_t) N);
        for (int i = 0; i < N; ++i) v[(size_t) i] = (i > N / 3 && i < N / 2) ? 0.0f : gauss (rng);
    }
    std::vector<std::vector<float>> g ((size_t) K, std::vector<float> ((size_t) N, 0.0f));
    WeaveClock clock;
    const double inc = 3.0 / sr;
    for (int i = 0; i < N; ++i)
    {
        const float d = std::min (1.0f, (float) i / (float) (N / 4));
        const float angle = MathConstants<float>::halfPi * (float) clock.phase;
        g[0][(size_t) i] += 1.0f - d;
        g[(size_t) clock.current][(size_t) i] += d * std::cos (angle);
        g[(size_t) clock.next][(size_t) i] += d * std::sin (angle);
        clock.advance (inc);
    }

    int failures = 0;
    for (bool crossfeed : { true, false })
    {
        std::vector<double> refL ((size_t) (N + L), 0.0), refR ((size_t) (N + L), 0.0);
        for (int k = 0; k < K; ++k)
        {
            std::vector<float> gl ((size_t) N), gr ((size_t) N);
            for (int i = 0; i < N; ++i)
            {
                gl[(size_t) i] = x[0][(size_t) i] * g[(size_t) k][(size_t) i];
                gr[(size_t) i] = x[1][(size_t) i] * g[(size_t) k][(size_t) i];
            }
            const auto& t = tails[(size_t) k];
            auto add = [] (std::vector<double>& dst, const std::vector<double>& v) {
                for (size_t i = 0; i < std::min (dst.size(), v.size()); ++i) dst[i] += v[i];
            };
            add (refL, fftConvolve (gl, t[0]));
            add (refR, fftConvolve (gr, t[3]));
            if (crossfeed)
            {
                add (refR, fftConvolve (gl, t[1]));
                add (refL, fftConvolve (gr, t[2]));
            }
        }
        for (size_t headBlock : { (size_t) 64, (size_t) 256, (size_t) 1024 })
        {
            WeaveConvolver wc;
            std::vector<const WeaveConvolver::Response*> list;
            for (auto& t : tails) list.push_back (&t);
            wc.init (headBlock, std::max<size_t> (8192, 4 * headBlock), list, true);
            std::vector<float> outL ((size_t) (N + L), 0.0f), outR ((size_t) (N + L), 0.0f);
            std::uniform_int_distribution<int> blockLen (1, 700);
            const std::vector<float> zero ((size_t) (N + L), 0.0f);
            for (int pos = 0; pos < N + L;)
            {
                const int n = std::min (blockLen (rng), N + L - pos);
                std::array<const float*, WeaveClock::kTails> gp {};
                for (int k = 0; k < K; ++k)
                {
                    bool any = false;
                    for (int i = pos; i < std::min (N, pos + n) && ! any; ++i) any = g[(size_t) k][(size_t) i] != 0.0f;
                    gp[(size_t) k] = any ? g[(size_t) k].data() + pos : nullptr;
                }
                const float* l = pos < N ? x[0].data() + pos : zero.data();
                const float* r = pos < N ? x[1].data() + pos : zero.data();
                if (pos < N && pos + n > N)
                {
                    const int head = N - pos;
                    wc.process (l, r, gp.data(), outL.data() + pos, outR.data() + pos, (size_t) head, crossfeed);
                    for (auto& p : gp) p = nullptr;
                    wc.process (zero.data(), zero.data(), gp.data(), outL.data() + pos + head, outR.data() + pos + head,
                                (size_t) (n - head), crossfeed);
                }
                else
                {
                    if (pos >= N) for (auto& p : gp) p = nullptr;
                    wc.process (l, r, gp.data(), outL.data() + pos, outR.data() + pos, (size_t) n, crossfeed);
                }
                pos += n;
            }
            const double res = residualDb (outL, outR, refL, refR, (size_t) (N + L));
            const bool ok = res < -100.0;
            failures += ok ? 0 : 1;
            std::cout << "convolver vs direct, crossfeed " << (crossfeed ? "on " : "off") << ", head block " << headBlock
                      << ": " << String (res, 1) << " dB " << (ok ? "ok" : "FAIL") << std::endl;
        }
    }
    return failures;
}

struct Run
{
    std::vector<float> l, r;
    double seconds = 0.0;
};

Run runEngine (std::shared_ptr<const BuiltIR> ir, double sr, int block, const std::vector<float>& inL,
               const std::vector<float>& inR)
{
    ConvolutionEngine eng;
    eng.prepare (sr, block);
    eng.loadIR (ir, {});
    const int total = (int) inL.size() / block * block;
    std::vector<float> out ((size_t) block * 2 * WetStreams::kNumStreams);
    WetStreams ws;
    for (size_t i = 0; i < ws.ch.size(); ++i) ws.ch[i] = out.data() + i * (size_t) block;
    Run r;
    r.l.assign ((size_t) total, 0.0f);
    r.r.assign ((size_t) total, 0.0f);
    const auto t0 = std::chrono::steady_clock::now();
    for (int pos = 0; pos < total; pos += block)
    {
        eng.process (inL.data() + pos, inR.data() + pos, ws, block, true);
        for (int s = 0; s < WetStreams::kNumStreams; ++s)
            for (int i = 0; i < block; ++i)
            {
                r.l[(size_t) (pos + i)] += ws.l (s)[i];
                r.r[(size_t) (pos + i)] += ws.r (s)[i];
            }
    }
    r.seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    return r;
}

int onsetOf (const BuiltIR& ir)
{
    std::vector<double> power ((size_t) ir.length(), 0.0);
    for (const auto* part : { &ir.ch, &ir.late })
        for (const auto& x : *part)
            for (size_t n = 0; n < x.size(); ++n) power[n] += (double) x[n] * x[n];
    const double peak = *std::max_element (power.begin(), power.end());
    for (size_t n = 0; n < power.size(); ++n)
        if (power[n] > 0.01 * peak) return (int) n;
    return 0;
}

const std::vector<std::pair<double, double>> kWindows { { 0.003, 0.01 }, { 0.01, 0.04 }, { 0.04, 0.16 }, { 0.16, 0.32 },
                                                         { 0.32, 0.55 }, { 0.6, 1.2 } };

double targetShare (double from, double to)
{
    double s = 0.0;
    const int steps = 200;
    for (int i = 0; i < steps; ++i) s += concert7::weaveShare (from + (to - from) * (i + 0.5) / steps);
    return s / steps;
}

int engineChecks (const File& dir, const String& id)
{
    const double sr = 48000.0;
    const int block = 256;
    Library lib;
    lib.scan (dir);
    const auto* p = lib.find (id);
    if (p == nullptr) { std::cout << "no program " << id << std::endl; return 1; }
    String err;
    auto src = skyloom::loadProgram (*p, Routing::TrueStereo, sr, err);
    if (src == nullptr) { std::cout << err << std::endl; return 1; }

    int failures = 0;
    for (bool split : { false, true })
    {
        DesignParams d;
        d.decay = src->nativeRT;
        d.splitLate = split;
        std::shared_ptr<const BuiltIR> still = designIR (*src, nullptr, d);
        d.strandCount = WeaveClock::kTails - 1;
        auto t0 = std::chrono::steady_clock::now();
        std::shared_ptr<const BuiltIR> ir = designIR (*src, nullptr, d);
        const double build = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        const int onset = onsetOf (*still);
        std::cout << id << (split ? ", early and late apart" : ", one response") << ": " << ir->chStrands.size() << " + "
                  << ir->lateStrands.size() << " strands of " << String ((ir->chStrands.empty() ? 0 : ir->chStrands[0][0].size()) / sr, 2)
                  << " s, build " << String (build, 2) << " s" << std::endl;

        double worst = 0.0;
        for (auto [part, strands] : { std::pair { &still->ch, &ir->chStrands }, std::pair { &still->late, &ir->lateStrands } })
            for (size_t k = 0; k < strands->size(); ++k)
            {
                double xy = 0.0, xx = 0.0, yy = 0.0;
                for (int c : { 0, 1, 2, 3 })
                    for (size_t i = 0; i < (*strands)[k][(size_t) c].size() && i < (*part)[(size_t) c].size(); ++i)
                    {
                        const double a = (*part)[(size_t) c][i], b = (*strands)[k][(size_t) c][i];
                        xy += a * b; xx += a * a; yy += b * b;
                    }
                if (yy > 0.0) worst = std::max (worst, std::abs (xy / std::sqrt (xx * yy)));
            }
        std::cout << "  strands vs the response: largest correlation " << String (worst, 3) << std::endl;
        if (worst > 0.1) { ++failures; std::cout << "FAIL strands correlate with the response" << std::endl; }

        const int hits = 8, span = (int) (1.3 * sr), gap = still->length() + (int) (0.5 * sr);
        std::vector<int> at;
        for (int h = 0; h < hits; ++h) at.push_back ((int) (sr + h * gap + 0.37 * (h % 3) * sr + 0.113 * h * sr));
        const int total = at.back() + span + 4 * block;
        std::vector<float> inL ((size_t) total, 0.0f), inR ((size_t) total, 0.0f);
        for (int a : at) inL[(size_t) a] = 1.0f;
        const auto moving = runEngine (ir, sr, block, inL, inR);
        const auto fixed = runEngine (still, sr, block, inL, inR);
        std::cout << "  " << hits << " impulses through the engine, share of the power that differs between them (target from the measured curve):" << std::endl;
        for (auto [from, to] : kWindows)
        {
            const int a0 = onset + (int) (from * sr), a1 = onset + (int) (to * sr);
            double v = 0.0, c = 0.0, eM = 0.0, eF = 0.0;
            for (int i = a0; i < a1; ++i)
                for (const auto* ch : { &moving.l, &moving.r })
                {
                    double m = 0.0;
                    for (int a : at) m += (*ch)[(size_t) (a + i)];
                    m /= hits;
                    for (int a : at) { const double x = (*ch)[(size_t) (a + i)]; v += (x - m) * (x - m); eM += x * x; }
                    c += m * m;
                }
            for (int i = a0; i < a1; ++i)
                for (const auto* ch : { &fixed.l, &fixed.r })
                    for (int a : at) eF += (double) (*ch)[(size_t) (a + i)] * (*ch)[(size_t) (a + i)];
            const double share = (v / (hits - 1)) / (v / (hits - 1) + c);
            const double target = targetShare (from, to);
            const double level = 10.0 * std::log10 (eM / eF);
            std::cout << "    " << String (1000 * from, 0) << " .. " << String (1000 * to, 0) << " ms: " << String (100 * share, 2)
                      << " % (" << String (100 * target, 2) << " %), level vs static " << String (level, 2) << " dB" << std::endl;
            const bool ok = target > 0.0 ? share > 0.4 * target && share < 1.8 * target : share < 0.001;
            if (! ok || std::abs (level) > 0.5) { ++failures; std::cout << "FAIL movement off the curve" << std::endl; }
        }

        const int secs = 20;
        std::mt19937 rng (11);
        std::normal_distribution<float> gauss;
        std::vector<float> nL ((size_t) (secs * sr)), nR ((size_t) (secs * sr));
        for (size_t i = 0; i < nL.size(); ++i) { nL[i] = 0.1f * gauss (rng); nR[i] = 0.1f * gauss (rng); }
        const auto a = runEngine (still, sr, block, nL, nR);
        const auto b = runEngine (ir, sr, block, nL, nR);
        auto level = [&] (const Run& r) {
            double e = 0.0;
            for (size_t i = (size_t) (8 * sr); i < r.l.size(); ++i) e += (double) r.l[i] * r.l[i] + (double) r.r[i] * r.r[i];
            return 10.0 * std::log10 (e);
        };
        const double change = level (b) - level (a);
        std::cout << "  steady noise: level change " << String (change, 2) << " dB, CPU " << String (100.0 * a.seconds / secs, 2)
                  << " % static, " << String (100.0 * b.seconds / secs, 2) << " % with Weave" << std::endl;
        if (std::abs (change) > 0.2) { ++failures; std::cout << "FAIL Weave changed the level" << std::endl; }
    }
    return failures;
}

double residentMb()
{
   #if defined (__GLIBC__)
    const auto m = mallinfo2();
    return (double) (m.uordblks + m.hblkhd) / 1048576.0;
   #else
    return 0.0;
   #endif
}

int processorLoad()
{
    using Set = AudioChannelSet;
    const double rate = 48000.0;
    const int block = 512;
    int failures = 0;
    for (auto [name, set] : { std::pair<const char*, Set> { "stereo", Set::stereo() }, { "7.1.4", Set::create7point1point4() } })
    {
        const double base = residentMb();
        skyloom::SkyloomProcessor proc;
        AudioProcessor::BusesLayout layout;
        layout.inputBuses.add (set);
        layout.inputBuses.add (Set::disabled());
        layout.outputBuses.add (set);
        proc.setBusesLayout (layout);
        proc.setRateAndBufferSizeDetails (rate, block);
        proc.prepareToPlay (rate, block);
        proc.setWeaveForChecks (false);
        settle (proc, block, rate);
        const int nCh = set.size();
        auto run = [&] (double seconds) {
            AudioBuffer<float> buf (nCh, block);
            MidiBuffer midi;
            Random rng (5);
            const int blocks = (int) (seconds * rate) / block;
            double busy = 0.0, peak = 0.0;
            bool finite = true;
            for (int b = 0; b < blocks; ++b)
            {
                for (int c = 0; c < nCh; ++c)
                    for (int i = 0; i < block; ++i) buf.setSample (c, i, 0.05f * (rng.nextFloat() - 0.5f));
                const auto t0 = std::chrono::steady_clock::now();
                proc.processBlock (buf, midi);
                busy += std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
                for (int c = 0; c < nCh; ++c)
                    for (int i = 0; i < block; ++i)
                    {
                        const float v = buf.getSample (c, i);
                        finite = finite && std::isfinite (v);
                        peak = std::max (peak, (double) std::abs (v));
                    }
            }
            return std::make_tuple (100.0 * busy / seconds, peak, finite);
        };
        auto [cpuOff, peakOff, okOff] = run (6.0);
        const double memOff = residentMb() - base;
        proc.setWeaveForChecks (true);
        settle (proc, block, rate);
        auto [cpuOn, peakOn, okOn] = run (6.0);
        const double memOn = residentMb() - base;
        setParam (proc, ParamID::early, -1.0f);
        settle (proc, block, rate);
        auto [cpu2, peak2, ok2] = run (6.0);
        Thread::sleep (300);
        const double memAfter = residentMb() - base;
        std::cout << name << " (" << proc.numPlanes() << " planes): Weave off " << String (cpuOff, 2) << " % CPU, "
                  << String (memOff, 0) << " MB; on " << String (cpuOn, 2) << " % CPU, " << String (memOn, 0)
                  << " MB; after a rebuild " << String (cpu2, 2) << " % CPU, " << String (memAfter, 0) << " MB" << std::endl;
        if (! (okOff && okOn && ok2) || peakOn > 4.0 * std::max (peakOff, 1e-6)) { ++failures; std::cout << "FAIL output" << std::endl; }
    }
    return failures;
}

int processorTones()
{
    const double rate = 48000.0;
    const int block = 512;
    skyloom::SkyloomProcessor proc;
    proc.setPlayConfigDetails (2, 2, rate, block);
    proc.prepareToPlay (rate, block);
    settle (proc, block, rate);
    setParam (proc, ParamID::mix, 100.0f);
    std::cout << "plugin output, mix 100 %, held tones (16 from 200 Hz to 5 kHz), level at the tone in 50 ms windows, " << proc.getStatus().presetName << ":" << std::endl;
    for (bool on : { false, true })
    {
        proc.setWeaveForChecks (on);
        settle (proc, block, rate);
        double sumSd = 0.0, sumRange = 0.0;
        for (int t = 0; t < 16; ++t)
        {
            const double f = 200.0 * std::pow (25.0, t / 15.0);
            const int total = (int) (12 * rate) / block, from = (int) (6 * rate), win = (int) (0.05 * rate);
            std::vector<float> out ((size_t) (total * block));
            AudioBuffer<float> buf (2, block);
            MidiBuffer midi;
            for (int b = 0; b < total; ++b)
            {
                for (int i = 0; i < block; ++i)
                {
                    const float v = 0.1f * (float) std::sin (2.0 * MathConstants<double>::pi * f * (double) (b * block + i) / rate);
                    buf.setSample (0, i, v);
                    buf.setSample (1, i, v);
                }
                proc.processBlock (buf, midi);
                std::copy (buf.getReadPointer (0), buf.getReadPointer (0) + block, out.begin() + b * block);
            }
            std::vector<double> db;
            for (int a0 = from; a0 + win <= (int) out.size(); a0 += win)
            {
                double re = 0.0, im = 0.0;
                for (int i = a0; i < a0 + win; ++i)
                {
                    const double ph = 2.0 * MathConstants<double>::pi * f * (double) i / rate;
                    re += out[(size_t) i] * std::cos (ph);
                    im += out[(size_t) i] * std::sin (ph);
                }
                db.push_back (10.0 * std::log10 (re * re + im * im + 1e-30));
            }
            double m = 0.0, q = 0.0, lo = 1e9, hi = -1e9;
            for (double v : db) { m += v; lo = std::min (lo, v); hi = std::max (hi, v); }
            m /= (double) db.size();
            for (double v : db) q += (v - m) * (v - m);
            sumSd += std::sqrt (q / (double) db.size());
            sumRange += hi - lo;
        }
        std::cout << "  Weave " << (on ? "on " : "off") << ": spread " << String (sumSd / 16, 2) << " dB, range " << String (sumRange / 16, 1) << " dB" << std::endl;
    }
    return 0;
}
} // namespace weavecheck

int cmdWeave (const File& dir, const String& id)
{
    MessageManager::getInstance();
    int failures = weavecheck::convolverExactness();
    failures += weavecheck::engineChecks (dir, id);
    failures += weavecheck::processorLoad();
    failures += weavecheck::processorTones();
    std::cout << (failures == 0 ? "weave: all ok" : "weave: FAILURES " + String (failures)) << std::endl;
    return failures == 0 ? 0 : 1;
}

int cmdCaptures (const File& root, const StringArray& ids)
{
    using namespace weavecheck;
    const double sr = 48000.0;
    const int block = 256;
    const auto folder = root != File() ? root : skyloom::Shared::findCaptures ({});
    Library lib;
    lib.useCaptures (folder);
    if (! lib.usesCaptures()) { std::cout << "no LiquidSonics captures found" << std::endl; return 1; }
    std::cout << folder.getFullPathName() << ": " << lib.getPrograms().size() << " programs, early patterns "
              << lib.getErPatternPrograms().size() << std::endl;
    for (const auto& c : lib.getCategories())
    {
        int n = 0, takes = 0;
        for (const auto& p : lib.getPrograms())
            if (p.category == c) { ++n; takes += (int) p.captures.heads.size(); }
        std::cout << "  " << c << " " << n << " (" << takes << " captures)" << std::endl;
    }

    int failures = 0;
    for (const auto& id : ids)
    {
        const auto* p = lib.find (id);
        if (p == nullptr) { std::cout << "no program " << id << std::endl; ++failures; continue; }
        for (auto routing : { Routing::TrueStereo, Routing::MonoToStereo })
        {
            String err;
            auto t0 = std::chrono::steady_clock::now();
            auto src = skyloom::loadProgram (*p, routing, sr, err);
            const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            if (src == nullptr) { std::cout << err << std::endl; ++failures; continue; }
            {
                String e2;
                auto t1 = std::chrono::steady_clock::now();
                skyloom::loadProgram (*p, routing, sr, e2, false);
                std::cout << "  capture 1 only: load " << String (std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count(), 3) << " s" << std::endl;
                std::array<std::vector<float>, 4> raw;
                double fileRate = 0.0;
                t1 = std::chrono::steady_clock::now();
                skyloom::readProgramFile ({ p->captures.heads[0], nullptr, 0, "h" }, raw, fileRate, Routing::TrueStereo, e2);
                skyloom::readProgramFile ({ p->captures.tails[0], nullptr, 0, "t" }, raw, fileRate, Routing::TrueStereo, e2);
                std::cout << "    of which decoding the two files " << String (std::chrono::duration<double> (std::chrono::steady_clock::now() - t1).count(), 3) << " s" << std::endl;
            }
            std::cout << id << (routing == Routing::MonoToStereo ? " (mono to stereo)" : "") << ": " << 1 + src->lateTakes.size()
                      << " captures, " << String (src->length() / sr, 2) << " s, RT " << String (src->nativeRT, 2) << " s, load "
                      << String (load, 2) << " s" << std::endl;

            std::vector<std::array<std::vector<float>, 4>> takes;
            takes.push_back (src->ch);
            for (size_t k = 0; k < src->lateTakes.size(); ++k)
            {
                auto t = src->earlyTakes[k];
                for (int c = 0; c < 4; ++c)
                    for (size_t i = 0; i < t[(size_t) c].size(); ++i) t[(size_t) c][i] += src->lateTakes[k][(size_t) c][i];
                takes.push_back (t);
            }

            for (bool split : { false, true })
            {
                DesignParams d;
                d.decay = src->nativeRT;
                d.splitLate = split;
                std::shared_ptr<const BuiltIR> still = designIR (*src, nullptr, d);
                d.strandCount = WeaveClock::kTails - 1;
                t0 = std::chrono::steady_clock::now();
                std::shared_ptr<const BuiltIR> ir = designIR (*src, nullptr, d);
                const double build = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();

                double worst = 0.0;
                size_t longest = 0;
                for (int k = 0; k < d.strandCount; ++k)
                {
                    const auto& want = takes[(size_t) k % takes.size()];
                    for (int c = 0; c < 4; ++c)
                    {
                        auto sample = [&] (const std::array<std::vector<float>, 4>& x, size_t i) {
                            return i < x[(size_t) c].size() ? (double) x[(size_t) c][i] : 0.0;
                        };
                        for (size_t i = 0; i < want[(size_t) c].size(); ++i)
                        {
                            double v = sample (ir->ch, i) + sample (ir->chStrands[(size_t) k], i);
                            if (split) v += sample (ir->late, i) + sample (ir->lateStrands[(size_t) k], i);
                            worst = std::max (worst, std::abs (v - want[(size_t) c][i]));
                        }
                        longest = std::max (longest, ir->chStrands[(size_t) k][(size_t) c].size());
                        if (split) longest = std::max (longest, ir->lateStrands[(size_t) k][(size_t) c].size());
                    }
                }
                std::cout << "  " << (split ? "early and late apart" : "one response") << ": " << ir->chStrands.size() << " + "
                          << ir->lateStrands.size() << " strands, longest " << String (longest / sr, 2) << " s, build "
                          << String (build, 2) << " s; mean + strand k = capture k, max error " << String (worst, 9) << std::endl;
                if (worst > 1e-4) { ++failures; std::cout << "FAIL strands do not rebuild the captures" << std::endl; }
                {
                    auto longer = d;
                    longer.decay = 2.0f * src->nativeRT;
                    const auto t1 = std::chrono::steady_clock::now();
                    auto l = designIR (*src, nullptr, longer);
                    longer.strandCount = 0;
                    const auto t2 = std::chrono::steady_clock::now();
                    designIR (*src, nullptr, longer);
                    const auto t3 = std::chrono::steady_clock::now();
                    std::cout << "    decay x2: build " << String (std::chrono::duration<double> (t2 - t1).count(), 2) << " s with the 8 captures, "
                              << String (std::chrono::duration<double> (t3 - t2).count(), 2) << " s without, " << String (l->length() / sr, 2) << " s long" << std::endl;
                }

                if (routing != Routing::TrueStereo) continue;
                const int onset = onsetOf (*still);
                const int hits = 8, gap = still->length() + (int) (0.5 * sr);
                std::vector<int> at;
                for (int h = 0; h < hits; ++h) at.push_back ((int) (sr + h * gap + 0.37 * (h % 3) * sr + 0.113 * h * sr));
                const int total = at.back() + still->length() + 4 * block;
                std::vector<float> inL ((size_t) total, 0.0f), inR ((size_t) total, 0.0f);
                for (int a : at) inL[(size_t) a] = 1.0f;
                const auto moving = runEngine (ir, sr, block, inL, inR);
                std::cout << "    moving share of 8 impulses:";
                for (auto [from, to] : std::vector<std::pair<double, double>> { { 0.003, 0.04 }, { 0.04, 0.16 }, { 0.16, 0.32 },
                                                                                { 0.32, 0.6 }, { 0.6, 1.2 }, { 1.2, 2.4 } })
                {
                    const int a0 = onset + (int) (from * sr), a1 = std::min (onset + (int) (to * sr), still->length());
                    if (a1 <= a0) break;
                    double v = 0.0, c = 0.0;
                    for (int i = a0; i < a1; ++i)
                        for (const auto* ch : { &moving.l, &moving.r })
                        {
                            double m = 0.0;
                            for (int a : at) m += (*ch)[(size_t) (a + i)];
                            m /= hits;
                            for (int a : at) { const double x = (*ch)[(size_t) (a + i)]; v += (x - m) * (x - m); }
                            c += m * m;
                        }
                    std::cout << "  " << String (1000 * from, 0) << "-" << String (1000 * to, 0) << " ms "
                              << String (100 * (v / (hits - 1)) / (v / (hits - 1) + c), 1) << " %";
                }
                std::cout << std::endl;

                const int secs = 20;
                std::mt19937 rng (11);
                std::normal_distribution<float> gauss;
                std::vector<float> nL ((size_t) (secs * sr)), nR ((size_t) (secs * sr));
                for (size_t i = 0; i < nL.size(); ++i) { nL[i] = 0.1f * gauss (rng); nR[i] = 0.1f * gauss (rng); }
                const auto a = runEngine (still, sr, block, nL, nR);
                const auto b = runEngine (ir, sr, block, nL, nR);
                std::vector<double> perSec;
                double ea = 0.0, eb = 0.0;
                for (int sec = 8; sec < secs; ++sec)
                {
                    double x = 0.0, y = 0.0;
                    for (size_t i = (size_t) (sec * sr); i < (size_t) ((sec + 1) * sr); ++i)
                    {
                        x += (double) a.l[i] * a.l[i] + (double) a.r[i] * a.r[i];
                        y += (double) b.l[i] * b.l[i] + (double) b.r[i] * b.r[i];
                    }
                    ea += x; eb += y;
                    perSec.push_back (10.0 * std::log10 (y / x));
                }
                const auto [lo, hi] = std::minmax_element (perSec.begin(), perSec.end());
                std::cout << "    steady noise vs capture 1: " << String (10.0 * std::log10 (eb / ea), 2) << " dB (per second "
                          << String (*lo, 2) << " .. " << String (*hi, 2) << "), CPU " << String (100.0 * a.seconds / secs, 2)
                          << " % static, " << String (100.0 * b.seconds / secs, 2) << " % with Weave" << std::endl;
            }
        }
    }
    return failures == 0 ? 0 : 1;
}

int cmdHandover (const File& root, const String& id)
{
    using namespace weavecheck;
    const double sr = 48000.0;
    const int block = 512;
    Library lib;
    if (id.startsWith ("LS/")) lib.useCaptures (root != File() ? root : skyloom::Shared::findCaptures ({}));
    else lib.scan (File::getCurrentWorkingDirectory().getChildFile ("resources/ir"));
    const auto* p = lib.find (id);
    if (p == nullptr) { std::cout << "no program " << id << std::endl; return 1; }
    String err;
    auto src = skyloom::loadProgram (*p, Routing::TrueStereo, sr, err);
    if (src == nullptr) { std::cout << err << std::endl; return 1; }
    auto secs = [] (auto t0) { return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); };
    for (bool weave : { false, true })
    {
        DesignParams d;
        d.decay = 2.0f * src->nativeRT;
        d.strandCount = weave ? WeaveClock::kTails - 1 : 0;
        auto t0 = std::chrono::steady_clock::now();
        std::shared_ptr<const BuiltIR> ir = designIR (*src, nullptr, d);
        const double tDesign = secs (t0);

        TrueStereoConvolver c;
        t0 = std::chrono::steady_clock::now();
        c.load (ir, 256, 8192);
        const double tLoad = secs (t0);

        ConvolutionEngine eng;
        eng.prepare (sr, block);
        std::mt19937 rng (3);
        std::normal_distribution<float> g;
        std::vector<float> l ((size_t) block), r ((size_t) block), ol ((size_t) block), orr ((size_t) block);
        eng.loadIR (ir, {});
        for (int i = 0; i < (int) (9.0 * sr) / block; ++i)
        {
            for (int k = 0; k < block; ++k) { l[(size_t) k] = 0.1f * g (rng); r[(size_t) k] = 0.1f * g (rng); }
            eng.process (l.data(), r.data(), ol.data(), orr.data(), block, true);
        }
        d.decay = 1.5f * src->nativeRT;
        auto ir2 = designIR (*src, nullptr, d);
        t0 = std::chrono::steady_clock::now();
        eng.loadIR (ir2, {});
        const double tHandover = secs (t0);
        std::cout << id << (weave ? " with Weave" : " static") << ": " << ir->chStrands.size() + ir->lateStrands.size() << " strands, "
                  << String (ir->length() / sr, 2) << " s; design " << String (tDesign, 3) << " s, convolver load " << String (tLoad, 3)
                  << " s, loadIR with 3 s warm-up " << String (tHandover, 3) << " s" << std::endl;
    }
    return 0;
}

int cmdLive (double rate, int block)
{
    MessageManager::getInstance();
    auto start = std::chrono::steady_clock::now();
    auto now = [&] { return std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count(); };
    skyloom::SkyloomProcessor proc;
    proc.setPlayConfigDetails (2, 2, rate, block);
    proc.prepareToPlay (rate, block);
    AudioBuffer<float> buf (2, block);
    MidiBuffer midi;
    std::mt19937 rng (5);
    std::normal_distribution<float> g;
    const double blockSec = block / rate;
    int64 blocks = 0, late = 0;
    double busy = 0.0, worstBlock = 0.0, clockStart = now();
    auto tick = [&] {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < block; ++i) buf.setSample (c, i, 0.05f * g (rng));
        const auto p0 = std::chrono::steady_clock::now();
        proc.processBlock (buf, midi);
        const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - p0).count();
        busy += took;
        worstBlock = std::max (worstBlock, took);
        if (took > blockSec) ++late;
        ++blocks;
        std::this_thread::sleep_until (start + std::chrono::duration<double> (clockStart + blocks * blockSec));
    };
    auto waitFor = [&] (std::function<bool (const BuiltIR&)> ok, double from) {
        while (now() - from < 30.0)
        {
            tick();
            if (auto ir = proc.getCurrentIR(); ir != nullptr && ok (*ir)) return now() - from;
        }
        return -1.0;
    };
    auto woven = [] (const BuiltIR& ir) { return ! ir.chStrands.empty(); };
    const double tFirst = waitFor ([] (const BuiltIR&) { return true; }, 0.0);
    const double tWoven = waitFor (woven, 0.0);
    std::cout << proc.getStatus().category << " " << proc.getStatus().presetName << ": open to first sound " << String (tFirst, 3)
              << " s, to Weave " << String (tWoven, 3) << " s" << std::endl;
    for (int i = 0; i < (int) (2.0 / blockSec); ++i) tick();
    for (float target : { 4.0f, 6.0f, 3.0f })
    {
        const double t0 = now();
        setParam (proc, ParamID::decay, target);
        auto at = [target] (const BuiltIR& ir) { return std::abs (ir.targetRT - target) < 0.01f; };
        const double a = waitFor (at, t0);
        const double b = waitFor ([&] (const BuiltIR& ir) { return at (ir) && woven (ir); }, t0);
        std::cout << "decay -> " << target << " s: heard after " << String (a, 3) << " s, with Weave after " << String (b, 3) << " s" << std::endl;
        for (int i = 0; i < (int) (2.0 / blockSec); ++i) tick();
    }
    {
        float v = 2.0f;
        double worstLag = 0.0;
        for (int k = 0; k < 30; ++k)
        {
            v += 0.1f;
            setParam (proc, ParamID::decay, v);
            const double t0 = now();
            for (int i = 0; i < (int) (0.033 / blockSec) + 1; ++i) tick();
            ignoreUnused (t0);
        }
        const double dragEnd = now();
        auto at = [v] (const BuiltIR& ir) { return std::abs (ir.targetRT - v) < 0.01f; };
        const double a = waitFor (at, dragEnd);
        const double b = waitFor ([&] (const BuiltIR& ir) { return at (ir) && woven (ir); }, dragEnd);
        ignoreUnused (worstLag);
        std::cout << "1 s drag to " << v << " s: final value heard " << String (a, 3) << " s after the drag ended, with Weave "
                  << String (b, 3) << " s" << std::endl;
    }
    std::cout << "audio thread: " << String (100.0 * busy / (blocks * blockSec), 1) << " % of real time on average, worst block "
              << String (1000.0 * worstBlock, 2) << " ms (budget " << String (1000.0 * blockSec, 2) << " ms), " << late << " of "
              << blocks << " blocks over budget" << std::endl;
    return 0;
}

int main (int argc, char* argv[])
{
    ScopedJuceInitialiser_GUI juce;
    StringArray args;
    for (int i = 1; i < argc; ++i) args.add (argv[i]);
    auto opt = [&] (const String& name, const String& def) {
        const int i = args.indexOf (name);
        return i >= 0 && i + 1 < args.size() ? args[i + 1] : def;
    };
    const File dir = File::getCurrentWorkingDirectory().getChildFile (opt ("--ir", "resources/ir"));
    const double rate = opt ("--rate", "48000").getDoubleValue();
    const String cmd = args.isEmpty() ? String ("help") : args[0];

    if (cmd == "scan") return cmdScan (dir);
    if (cmd == "check") return cmdCheck (dir, rate, opt ("--threads", "8").getIntValue(), args.contains ("--timings"));
    if (cmd == "conv") return cmdConv (dir, opt ("--program", "Halls/Large Hall"), rate, opt ("--block", "256").getIntValue(), args.contains ("--verbose"));

    if (cmd == "vst3") return cmdVst3 (opt ("--path", ""), rate, opt ("--block", "512").getIntValue());
    if (cmd == "surround") return cmdSurround (rate, opt ("--block", "512").getIntValue());
    if (cmd == "sursweep") return cmdSurAll (rate, opt ("--block", "512").getIntValue(), args.contains ("--quick"));
    if (cmd == "rt") { StringArray n; for (int i = 1; i < args.size(); ++i) n.add (args[i]); return cmdRt (n); }
    if (cmd == "weave") return cmdWeave (dir, opt ("--program", "Halls/Large Hall"));
    if (cmd == "captures")
    {
        StringArray ids;
        for (int i = 1; i < args.size(); ++i)
            if (args[i].startsWith ("LS/")) ids.add (args[i]);
        if (ids.isEmpty()) ids.addArray ({ "LS/Halls1/16 Amsterdam Hall", "LS/Halls2/01 Large Hall" });
        return cmdCaptures (File (opt ("--ls", "")), ids);
    }
    if (cmd == "handover") return cmdHandover (File (opt ("--ls", "")), opt ("--program", "LS/Halls1/16 Amsterdam Hall"));
    if (cmd == "live") return cmdLive (rate, opt ("--block", "512").getIntValue());
    if (cmd == "golden") return cmdGolden (File::getCurrentWorkingDirectory().getChildFile (opt ("--out", "build/golden.f32")), opt ("--block", "512").getIntValue());
    if (cmd == "plugin") return cmdPlugin (rate, opt ("--block", "512").getIntValue());
    if (cmd == "levels") return cmdLevels (File::getCurrentWorkingDirectory().getChildFile (opt ("--out", "build/levels")), rate,
                                           opt ("--block", "512").getIntValue());
    if (cmd == "import") return cmdImport (File::getCurrentWorkingDirectory().getChildFile (opt ("--out", "build/import")), File (opt ("--archive", "")), rate, opt ("--block", "512").getIntValue());
    if (cmd == "gui") return cmdGui (File::getCurrentWorkingDirectory().getChildFile (opt ("--out", "build/gui")), rate, opt ("--block", "512").getIntValue(), opt ("--theme", "0").getIntValue(), opt ("--scale", "1").getFloatValue());

    std::cout << "skyloom7-dev plugin [--block n] | scan | check [--timings] [--threads n] | conv [--program id] [--block n]  [--ir dir] [--rate hz]"
              << std::endl;
    return cmd == "help" ? 0 : 1;
}
