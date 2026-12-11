// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later
// Processor adapted from Concert7 (Philip Schopen, GPL-3.0-or-later)

#include "Processor.h"
#include "Editor.h"
#include <thread>

namespace skyloom
{
using namespace juce;
using namespace concert7;

class SkyloomProcessor::Builder : public Thread
{
public:
    explicit Builder (SkyloomProcessor& p) : Thread ("Skyloom 7 IR builder"), owner (p) {}

    void run() override
    {
        while (! threadShouldExit())
        {
            wake.wait (40);
            if (threadShouldExit()) break;
            if (! owner.rebuildRequested.load() && owner.upgradePending.load()
                && Time::getMillisecondCounterHiRes() - owner.lastRequestMs.load() >= kSettleMs)
                owner.rebuildRequested = true;
            if (owner.rebuildRequested.load())
            {
                owner.building = true;
                owner.rebuildRequested = false;
                owner.buildNow();
            }
            else if (std::unique_lock<std::mutex> lk (owner.buildMutex, std::try_to_lock); lk.owns_lock())
                for (auto& pl : owner.planes)
                    pl->engine.releaseRetired();
        }
    }

    void trigger() { wake.signal(); }

private:
    SkyloomProcessor& owner;
    WaitableEvent wake;
};

SkyloomProcessor::SkyloomProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "Skyloom7", createParameterLayout())
{
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<AudioProcessorParameterWithID*> (p))
            apvts.addParameterListener (withId->paramID, this);

    wantCaptures = shared->hasCaptures();
    presetId = shared->getDefaultProgramId (usingCaptures());
    userPresetChange = true;

    builder = std::make_unique<Builder> (*this);
    builder->startThread (Thread::Priority::normal);
}

SkyloomProcessor::~SkyloomProcessor()
{
    cancelPendingUpdate();
    abortBuild = true;
    builder->signalThreadShouldExit();
    builder->trigger();
    builder->stopThread (5000);
    for (auto* p : getParameters())
        if (auto* withId = dynamic_cast<AudioProcessorParameterWithID*> (p))
            apvts.removeParameterListener (withId->paramID, this);
}

bool SkyloomProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    if (out == AudioChannelSet::stereo())
    {
        if (in != AudioChannelSet::stereo() && in != AudioChannelSet::mono()) return false;
    }
    else if (! surroundOutputSupported (out) || ! surroundInputFits (in, out))
        return false;
    return true;
}

WetStreams SkyloomProcessor::Plane::streams()
{
    WetStreams s;
    s.ch = { wet.getWritePointer (0), wet.getWritePointer (1), wetLate.getWritePointer (0), wetLate.getWritePointer (1),
             wetLate.getWritePointer (2), wetLate.getWritePointer (3) };
    return s;
}

void SkyloomProcessor::configurePlanes (int block, int convBlock, bool chunked, bool half)
{
    const auto in = getBus (true, 0) != nullptr && getBus (true, 0)->isEnabled() ? getBus (true, 0)->getCurrentLayout() : AudioChannelSet::stereo();
    const auto out = getBus (false, 0) != nullptr ? getBus (false, 0)->getCurrentLayout() : AudioChannelSet::stereo();
    lay = makeSurroundLayout (in.size() > 0 ? in : AudioChannelSet::stereo(), out.size() >= 2 ? out : AudioChannelSet::stereo());
    const int np = (int) lay.planes.size();
    if ((int) planes.size() != np)
    {
        planes.clear();
        for (int p = 0; p < np; ++p) planes.push_back (std::make_unique<Plane>());
    }
    const auto settings = readPostSettings();
    const double fs = currentSampleRate.load();
    const int delaySize = (int) std::ceil (0.05 * fs) + 2;
    for (int p = 0; p < np; ++p)
    {
        auto& pl = *planes[(size_t) p];
        pl.engine.prepare (convolutionRate.load(), convBlock, chunked ? (half ? kLowCpuBlock / 2 : kLowCpuBlock) : 0);
        pl.distanceRenderer.prepare (fs, block);
        pl.post.prepare (fs, p);
        pl.post.reset (settings);
        pl.wet.setSize (2, block);
        pl.wetLate.setSize (4, block);
        pl.send.setSize (2, block);
        pl.dryScratch.setSize (2, block);
        pl.delayed.setSize (2, lay.surround ? delaySize : 1);
        pl.delayed.clear();
        pl.delayPos = 0;
        pl.halfSend.setSize (2, convBlock);
        pl.halfWet.setSize (2 * WetStreams::kNumStreams, convBlock);
        for (auto& d : pl.decimators) d.reset();
        for (auto& i : pl.interpolators) i.reset();
        pl.chunkIn.setSize (2, chunked ? kLowCpuBlock : 1);
        pl.chunkOut.setSize (2 * WetStreams::kNumStreams, chunked ? kLowCpuBlock : 1);
        pl.chunkIn.clear();
        pl.chunkOut.clear();
        pl.silentSamples = 0;
        pl.derivedFrom.reset();
        pl.derived.reset();
        const int row = planeRow (lay, p, param (SurID::flip) > 0.5f);
        const float t = param (SurID::trim[row]);
        pl.trim = t <= kTrimOffDb + 0.01f ? 0.0 : Decibels::decibelsToGain ((double) t);
        pl.width = param (SurID::width[row]) * 0.01;
    }
    int size = 1;
    while (size < (int) std::ceil (0.1 * fs) + 2) size <<= 1;
    histMask = size - 1;
    hist.assign (lay.surround ? (size_t) np * 2 : 0, std::vector<float> ((size_t) size, 0.0f));
    histPos = 0;
    edgeMode = edgeFlags = -1;
    inBuf.setSize (std::max (1, lay.numIn), block);
    dryOut.setSize (lay.numOut, block);
    wetSum.setSize (lay.numOut, block);
    keyBuf.setSize (1, block);
    duckGain.setSize (1, block);
    delayLine.setSize (std::max (1, lay.numIn) + lay.numOut + 2 + 2 * np, chunked ? kLowCpuBlock : 1);
    delayLine.clear();
    capacity = block;
    outputChannels = lay.numOut;
    unsigned mask = 0;
    if (lay.surround)
        for (int p = 0; p < np; ++p) mask |= 1u << planeRow (lay, p, param (SurID::flip) > 0.5f);
    rowMask = (int) mask;
}

void SkyloomProcessor::ensureCapacity (int n)
{
    if (n <= capacity) return;
    for (auto& pl : planes)
    {
        pl->wet.setSize (2, n, false, false, true);
        pl->wetLate.setSize (4, n, false, false, true);
        pl->send.setSize (2, n, false, false, true);
        pl->dryScratch.setSize (2, n, false, false, true);
        if (! lowCpuActive.load())
        {
            pl->halfSend.setSize (2, n / 2 + 2, false, false, true);
            pl->halfWet.setSize (2 * WetStreams::kNumStreams, n / 2 + 2, false, false, true);
        }
    }
    inBuf.setSize (inBuf.getNumChannels(), n, false, false, true);
    dryOut.setSize (dryOut.getNumChannels(), n, false, false, true);
    wetSum.setSize (wetSum.getNumChannels(), n, false, false, true);
    keyBuf.setSize (1, n, false, false, true);
    duckGain.setSize (1, n, false, false, true);
    capacity = n;
}

void SkyloomProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    abortBuild = true;
    const bool chunked = lowCpu.load();
    const bool half = underSampling.load() && sampleRate >= 88200.0;
    {
        std::lock_guard<std::mutex> lk (buildMutex);
        abortBuild = false;
        prepared = false;

        hostBlockSize = std::max (16, samplesPerBlock);
        const int block = hostBlockSize;
        const int convolved = chunked ? kLowCpuBlock : block;
        const int convBlock = half ? convolved / 2 + 2 : convolved;
        currentSampleRate = sampleRate;
        convolutionRate = half ? sampleRate * 0.5 : sampleRate;
        lowCpuActive = chunked;
        underSamplingActive = half;
        ducker.prepare (sampleRate);
        configurePlanes (block, convBlock, chunked, half);
        chunkPos = 0;
        convolutionPaused = false;
        const auto direct = getDistanceState (false).direct;
        const float level = Decibels::decibelsToGain (param (SkyID::level));
        dryGainSmooth.reset (sampleRate, 0.03);
        wetGainSmooth.reset (sampleRate, 0.03);
        gainSmooth.reset (sampleRate, 0.03);
        const double m = ratioMixToMix (direct.mix);
        dryGainSmooth.setCurrentAndTargetValue ((float) mixDry (m));
        wetGainSmooth.setCurrentAndTargetValue ((float) mixWet (m) * level);
        gainSmooth.setCurrentAndTargetValue (Decibels::decibelsToGain (param (ParamID::gain)));
        lastBuiltRate = 0.0;
        recentBuilds.clear();
        prepared = true;
    }

    rebuildRequested = false;
    lastRequestMs = Time::getMillisecondCounterHiRes();
    buildNow();
    setLatencySamples (chunked ? kLowCpuBlock : 0);
}

void SkyloomProcessor::setLowCpu (bool on)
{
    if (lowCpu.exchange (on) == on) return;
    modesChanged = true;
    triggerAsyncUpdate();
    requestRebuild();
}

void SkyloomProcessor::setWeaveForChecks (bool on)
{
    if (weaveAllowed.exchange (on) != on)
        requestRebuild();
}

void SkyloomProcessor::setUnderSampling (bool on)
{
    if (underSampling.exchange (on) == on) return;
    modesChanged = true;
    triggerAsyncUpdate();
}

double SkyloomProcessor::getTailLengthSeconds() const
{
    const auto direct = getDistanceState (false).direct;
    double extra = 0.001 * (direct.delayMs + direct.gapMs);
    if (param (SkyID::vlfLevel) > kVlfOffDb + 0.03f)
        extra = std::max (extra, 0.001 * getEffectivePredelayMs() + 1.5 * param (SkyID::vlfTime));
    if (lay.surround) extra += 0.15;
    const double latency = lowCpuActive.load() ? kLowCpuBlock / std::max (1.0, currentSampleRate.load()) : 0.0;
    if (auto ir = getCurrentIR())
        return ir->length() / std::max (1.0, ir->sampleRate) + extra + latency;
    return 2.0 + extra + latency;
}

void SkyloomProcessor::convolve (Plane& pl, const float* inL, const float* inR, const WetStreams& out, int n, bool crossfeed)
{
    const auto range = FloatVectorOperations::findMinAndMax (inL, n).getUnionWith (FloatVectorOperations::findMinAndMax (inR, n));
    pl.silentSamples = std::max (-range.getStart(), range.getEnd()) < kSilence ? pl.silentSamples + n : 0;

    WetStreams target = out;
    const float* l = inL;
    const float* r = inR;
    int len = n;
    if (underSamplingActive.load())
    {
        float* halfL = pl.halfSend.getWritePointer (0);
        float* halfR = pl.halfSend.getWritePointer (1);
        len = pl.decimators[0].process (inL, halfL, n);
        pl.decimators[1].process (inR, halfR, n);
        for (size_t i = 0; i < target.ch.size(); ++i)
            target.ch[i] = pl.halfWet.getWritePointer ((int) i);
        l = halfL;
        r = halfR;
    }

    if (pl.silentSamples > silenceLimit.load (std::memory_order_relaxed) && pl.engine.skipSilence (len))
    {
        for (auto* ch : target.ch)
            FloatVectorOperations::clear (ch, len);
        if (&pl == planes.front().get()) convolutionPaused = true;
    }
    else
    {
        if (&pl == planes.front().get()) convolutionPaused = false;
        pl.engine.process (l, r, target, len, crossfeed);
    }

    if (underSamplingActive.load())
        for (size_t i = 0; i < target.ch.size(); ++i)
            pl.interpolators[i].process (target.ch[i], out.ch[i], n);
}

void SkyloomProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    if (n == 0) return;

    auto mainIn = getBusBuffer (buffer, true, 0);
    auto mainOut = getBusBuffer (buffer, false, 0);
    if (! prepared || buffer.getNumChannels() < std::max (getTotalNumInputChannels(), getTotalNumOutputChannels())
        || mainOut.getNumChannels() < 2 || planes.empty())
        return;
    if (mainOut.getNumChannels() != lay.numOut)
    {
        mainOut.clear();
        return;
    }

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto hostBpm = pos->getBpm())
                if (*hostBpm > 1.0 && std::abs (*hostBpm - bpm.load()) > 0.01)
                {
                    bpm = *hostBpm;
                    if (param (ParamID::predelaySync) > 0.5f || param (ParamID::delaySync) > 0.5f)
                        rebuildRequested = true;
                }

    if (isNonRealtime())
    {
        auto handedOver = [this] {
            for (auto& pl : planes)
                if (! pl->engine.hasHandover()) return false;
            return true;
        };
        for (int guard = 0; guard < 5000 && (rebuildRequested.load() || building.load()) && ! handedOver(); ++guard)
        {
            builder->trigger();
            std::this_thread::sleep_for (std::chrono::milliseconds (1));
        }
    }

    ensureCapacity (n);
    const int np = (int) planes.size();
    const int numIn = mainIn.getNumChannels();
    const int inCh = inBuf.getNumChannels();
    for (int c = 0; c < inCh; ++c)
    {
        if (c < numIn) FloatVectorOperations::copy (inBuf.getWritePointer (c), mainIn.getReadPointer (c), n);
        else if (c > 0 && numIn == 1 && ! lay.surround) FloatVectorOperations::copy (inBuf.getWritePointer (c), mainIn.getReadPointer (0), n);
        else FloatVectorOperations::clear (inBuf.getWritePointer (c), n);
    }
    const bool flip = param (SurID::flip) > 0.5f;
    const bool hard = param (SurID::hardCentre) > 0.5f;
    const bool hasCentre = lay.centreOut >= 0;
    const float phantom = lay.surround ? 0.70710678f : 1.0f;

    for (int c = 0; c < lay.numOut; ++c)
    {
        float* d = dryOut.getWritePointer (c);
        const int from = lay.dryFrom[(size_t) c];
        if (lay.surround && lay.monoIn && (c == lay.centreOut || c == lay.leftOut || c == lay.rightOut))
        {
            const float g = c == lay.centreOut ? (hard ? 1.0f : 0.0f) : ((hasCentre && hard) ? 0.0f : phantom);
            FloatVectorOperations::copyWithMultiply (d, inBuf.getReadPointer (0), g, n);
        }
        else if (from >= 0 && from < inCh) FloatVectorOperations::copy (d, inBuf.getReadPointer (from), n);
        else FloatVectorOperations::clear (d, n);
    }
    if (lay.surround)
    {
        for (int c = 0; c < numIn; ++c)
        {
            inMeterL.push (inBuf.getReadPointer (c), n);
            const int r = inputRow (lay, c, flip);
            if (r >= 0) inRowMeter[(size_t) r].push (inBuf.getReadPointer (c), n);
        }
    }
    else
    {
        inMeterL.push (dryOut.getReadPointer (0), n);
        inMeterR.push (dryOut.getReadPointer (1), n);
    }

    for (int p = 0; p < np; ++p)
    {
        const auto& P = lay.planes[(size_t) p];
        auto& pl = *planes[(size_t) p];
        float* a = pl.send.getWritePointer (0);
        float* b = pl.send.getWritePointer (1);
        if (lay.surround && lay.monoIn)
        {
            const float g = P.centre ? ((hasCentre && hard) ? 1.0f : 0.0f) : (P.front ? ((hasCentre && hard) ? 0.0f : phantom) : 0.0f);
            FloatVectorOperations::copyWithMultiply (a, inBuf.getReadPointer (0), g, n);
            FloatVectorOperations::copy (b, a, n);
            continue;
        }
        if (P.inA >= 0 && P.inA < inCh) FloatVectorOperations::copy (a, inBuf.getReadPointer (P.inA), n);
        else FloatVectorOperations::clear (a, n);
        if (P.mono()) FloatVectorOperations::copy (b, a, n);
        else if (P.inB >= 0 && P.inB < inCh) FloatVectorOperations::copy (b, inBuf.getReadPointer (P.inB), n);
        else FloatVectorOperations::copy (b, a, n);
    }

    const int mode = jlimit (0, kNumSurroundModes - 1, roundToInt (param (SurID::mode)));
    if (lay.surround)
    {
        const bool toCentre = param (SurID::toCentre) > 0.5f;
        const int flags = (toCentre ? 1 : 0) | (flip ? 2 : 0);
        if (mode != edgeMode || flags != edgeFlags)
        {
            edges = surroundEdges (lay, mode, toCentre, flip);
            edgeMode = mode;
            edgeFlags = flags;
        }
        const float xdb = param (SurID::xfeed);
        const float xg = xdb <= kXfeedOffDb + 0.05f ? 0.0f : Decibels::decibelsToGain (xdb);
        const int xd = std::min (histMask - 1, (int) std::lround (param (SurID::xdelay) * 0.001 * currentSampleRate.load()));
        const int slots = np * 2;
        float sum[64];
        for (int k = 0; k < n; ++k)
        {
            for (int p = 0; p < np; ++p)
            {
                hist[(size_t) p * 2][(size_t) histPos] = planes[(size_t) p]->send.getSample (0, k);
                hist[(size_t) p * 2 + 1][(size_t) histPos] = planes[(size_t) p]->send.getSample (1, k);
            }
            if (xg > 0.0f && ! edges.empty())
            {
                for (int s2 = 0; s2 < slots && s2 < 64; ++s2) sum[s2] = 0.0f;
                const int at = (histPos - xd) & histMask;
                for (const auto& e : edges)
                    sum[e.dst] += (float) e.gain * hist[(size_t) e.src][(size_t) at];
                for (int p = 0; p < np; ++p)
                {
                    auto& snd = planes[(size_t) p]->send;
                    if (lay.planes[(size_t) p].mono())
                    {
                        const float v = snd.getSample (0, k) + xg * sum[p * 2];
                        snd.setSample (0, k, v);
                        snd.setSample (1, k, v);
                    }
                    else
                    {
                        snd.setSample (0, k, snd.getSample (0, k) + xg * sum[p * 2]);
                        snd.setSample (1, k, snd.getSample (1, k) + xg * sum[p * 2 + 1]);
                    }
                }
            }
            histPos = (histPos + 1) & histMask;
        }
    }

    const bool crossfeed = crossfeedOn() && (! lay.surround || surroundPlaneCrossfeed (mode));
    auto sidechain = getBusCount (true) > 1 ? getBusBuffer (buffer, true, 1) : AudioBuffer<float>();
    if (lowCpuActive.load())
    {
        std::vector<float*> delayed;
        for (int c = 0; c < inCh; ++c) delayed.push_back (inBuf.getWritePointer (c));
        for (int c = 0; c < lay.numOut; ++c) delayed.push_back (dryOut.getWritePointer (c));
        delayed.push_back (sidechain.getNumChannels() > 0 ? sidechain.getWritePointer (0) : nullptr);
        delayed.push_back (sidechain.getNumChannels() > 1 ? sidechain.getWritePointer (1) : nullptr);
        for (auto& pl : planes)
        {
            delayed.push_back (pl->send.getWritePointer (0));
            delayed.push_back (pl->send.getWritePointer (1));
        }
        for (int done = 0; done < n;)
        {
            const int len = std::min (n - done, kLowCpuBlock - chunkPos);
            for (auto& pl : planes)
            {
                pl->chunkIn.copyFrom (0, chunkPos, pl->send.getReadPointer (0) + done, len);
                pl->chunkIn.copyFrom (1, chunkPos, pl->send.getReadPointer (1) + done, len);
                const auto streams = pl->streams();
                for (size_t i = 0; i < streams.ch.size(); ++i)
                    FloatVectorOperations::copy (streams.ch[i] + done, pl->chunkOut.getReadPointer ((int) i, chunkPos), len);
            }
            for (size_t ch = 0; ch < delayed.size(); ++ch)
                if (delayed[ch] != nullptr)
                    std::swap_ranges (delayed[ch] + done, delayed[ch] + done + len, delayLine.getWritePointer ((int) ch, chunkPos));
            chunkPos += len;
            done += len;
            if (chunkPos == kLowCpuBlock)
            {
                for (auto& pl : planes)
                {
                    WetStreams out;
                    for (size_t i = 0; i < out.ch.size(); ++i)
                        out.ch[i] = pl->chunkOut.getWritePointer ((int) i);
                    convolve (*pl, pl->chunkIn.getReadPointer (0), pl->chunkIn.getReadPointer (1), out, kLowCpuBlock, crossfeed);
                }
                chunkPos = 0;
            }
        }
    }
    else
    {
        for (auto& pl : planes)
            convolve (*pl, pl->send.getReadPointer (0), pl->send.getReadPointer (1), pl->streams(), n, crossfeed);
    }

    const float* keyL = inBuf.getReadPointer (0);
    const float* keyR = inBuf.getReadPointer (std::min (1, inCh - 1));
    if (lay.surround && inCh > 1)
    {
        float* key = keyBuf.getWritePointer (0);
        for (int k = 0; k < n; ++k)
        {
            float m = 0.0f;
            for (int c = 0; c < inCh; ++c) m = std::max (m, std::abs (inBuf.getSample (c, k)));
            key[k] = m;
        }
        keyL = keyR = key;
    }
    if (param (ParamID::duckSidechain) > 0.5f && sidechain.getNumChannels() > 0)
    {
        keyL = sidechain.getReadPointer (0);
        keyR = sidechain.getReadPointer (std::min (1, sidechain.getNumChannels() - 1));
    }
    const bool duckLate = (DuckMode) roundToInt (param (SkyID::duckMode)) == DuckMode::Late;
    float* g = duckGain.getWritePointer (0);
    const bool ducking = ducker.gains (keyL, keyR, g, n, param (ParamID::duckAmount), param (ParamID::duckThreshold),
                                       param (ParamID::duckRelease));

    const auto settings = readPostSettings();
    const auto direct = getDistanceState (false).direct;
    float vlfPeak = 0.0f;
    for (int p = 0; p < np; ++p)
    {
        auto& pl = *planes[(size_t) p];
        const auto streams = pl.streams();
        float* wetL = streams.l (0);
        float* wetR = streams.r (0);
        if (duckLate && ducking)
            for (int s = 1; s < WetStreams::kNumStreams; ++s)
            {
                FloatVectorOperations::multiply (streams.l (s), g, n);
                FloatVectorOperations::multiply (streams.r (s), g, n);
            }
        pl.post.process (wetL, wetR, pl.send.getReadPointer (0), pl.send.getReadPointer (1), keyL, keyR, n, settings,
                         duckLate && ducking ? g : nullptr);
        vlfPeak = std::max (vlfPeak, pl.post.takeVlfPeak());
        if (! duckLate && ducking)
        {
            FloatVectorOperations::multiply (wetL, g, n);
            FloatVectorOperations::multiply (wetR, g, n);
        }
        wetMeter.push (wetL, n);
        wetMeter.push (wetR, n);

        const auto& P = lay.planes[(size_t) p];
        float* dA = dryOut.getWritePointer (P.outA);
        float* dB = P.mono() ? pl.dryScratch.getWritePointer (0) : dryOut.getWritePointer (P.outB);
        if (P.mono()) FloatVectorOperations::copy (dB, dA, n);
        pl.distanceRenderer.process (dA, dB, wetL, wetR, n, direct);
    }
    vlfMeter.push (&vlfPeak, 1);

    const float level = Decibels::decibelsToGain (param (SkyID::level));
    const double mixPos = ratioMixToMix (direct.mix);
    dryGainSmooth.setTargetValue ((float) mixDry (mixPos));
    wetGainSmooth.setTargetValue ((float) mixWet (mixPos) * level);
    gainSmooth.setTargetValue (Decibels::decibelsToGain (param (ParamID::gain)));

    const int numOut = lay.numOut;
    const float* wetCh[64] = {};
    if (lay.surround)
    {
        wetSum.clear (0, n);
        const double fs = currentSampleRate.load();
        const double alpha = 1.0 - std::exp (-1.0 / (0.01 * fs));
        for (int p = 0; p < np; ++p)
        {
            const auto& P = lay.planes[(size_t) p];
            auto& pl = *planes[(size_t) p];
            const int row = planeRow (lay, p, flip);
            const float t = param (SurID::trim[row]);
            const double trimT = t <= kTrimOffDb + 0.01f ? 0.0 : Decibels::decibelsToGain ((double) t);
            const double widthT = param (SurID::width[row]) * 0.01;
            const int dsz = pl.delayed.getNumSamples();
            const int ds = std::min (dsz - 1, (int) std::lround (param (SurID::delay[row]) * 0.001 * fs));
            const float* l = pl.wet.getReadPointer (0);
            const float* r = pl.wet.getReadPointer (1);
            float* oa = wetSum.getWritePointer (P.outA);
            float* ob = P.mono() ? nullptr : wetSum.getWritePointer (P.outB);
            float* da = pl.delayed.getWritePointer (0);
            float* db = pl.delayed.getWritePointer (1);
            for (int k = 0; k < n; ++k)
            {
                pl.trim += alpha * (trimT - pl.trim);
                pl.width += alpha * (widthT - pl.width);
                double x, y;
                if (ob != nullptr)
                {
                    const double m = 0.5 * (l[k] + r[k]), sd = 0.5 * (l[k] - r[k]) * pl.width;
                    x = pl.trim * (m + sd);
                    y = pl.trim * (m - sd);
                }
                else
                {
                    x = pl.trim * 0.5 * (l[k] + r[k]);
                    y = 0.0;
                }
                da[pl.delayPos] = (float) x;
                db[pl.delayPos] = (float) y;
                int rp = pl.delayPos - ds;
                if (rp < 0) rp += dsz;
                oa[k] += da[rp];
                if (ob != nullptr) ob[k] += db[rp];
                pl.delayPos = pl.delayPos + 1 == dsz ? 0 : pl.delayPos + 1;
            }
        }
        for (int c = 0; c < numOut && c < 64; ++c) wetCh[c] = wetSum.getReadPointer (c);
    }
    else
    {
        wetCh[0] = planes.front()->wet.getReadPointer (0);
        wetCh[1] = planes.front()->wet.getReadPointer (1);
    }

    float* outCh[64] = {};
    const float* dryCh[64] = {};
    for (int c = 0; c < numOut && c < 64; ++c)
    {
        outCh[c] = mainOut.getWritePointer (c);
        dryCh[c] = dryOut.getReadPointer (c);
    }
    const int lfe = lay.lfeOut;
    for (int i = 0; i < n; ++i)
    {
        const float a = dryGainSmooth.getNextValue();
        const float b = wetGainSmooth.getNextValue();
        const float gg = gainSmooth.getNextValue();
        for (int c = 0; c < numOut && c < 64; ++c)
            outCh[c][i] = c == lfe ? dryCh[c][i] : (dryCh[c][i] * a + wetCh[c][i] * b) * gg;
    }
    if (lay.surround)
    {
        for (int c = 0; c < numOut; ++c)
        {
            outMeterL.push (outCh[c], n);
            const int r = outputRow (lay, c, flip);
            if (r >= 0) outRowMeter[(size_t) r].push (outCh[c], n);
        }
        unsigned mask = 0;
        for (int p = 0; p < np; ++p) mask |= 1u << planeRow (lay, p, flip);
        rowMask = (int) mask;
    }
    else
    {
        outMeterL.push (outCh[0], n);
        outMeterR.push (outCh[1], n);
    }
}

PostSettings SkyloomProcessor::readPostSettings() const
{
    PostSettings s;
    s.loShelfHz = param (SkyID::loShelfFreq);
    s.loShelfDb = param (SkyID::loShelfGain);
    s.hiShelfHz = param (SkyID::hiShelfFreq);
    s.hiShelfDb = param (SkyID::hiShelfGain);
    s.width = param (SkyID::width) * 0.01;
    s.vlfDb = param (SkyID::vlfLevel);
    s.vlfOn = s.vlfDb > kVlfOffDb + 0.03;
    s.vlfTime = param (SkyID::vlfTime);
    s.predelayMs = getEffectivePredelayMs();
    s.gateAmount = param (SkyID::gateAmount) * 0.01;
    s.gateAttackMs = param (SkyID::gateAttack);
    s.gateReleaseMs = param (SkyID::gateRelease);
    s.eqOn = param (SkyID::eqOn) > 0.5f;
    s.stageOn = { param (SkyID::eqLoCutOn) > 0.5f, param (SkyID::eqLowOn) > 0.5f, param (SkyID::eqMidOn) > 0.5f,
                  param (SkyID::eqHighOn) > 0.5f, param (SkyID::eqHiCutOn) > 0.5f };
    s.stageType = { kFiltHighpass, param (SkyID::eqLowShelf) > 0.5f ? kFiltLowShelf : kFiltPeak, kFiltPeak,
                    param (SkyID::eqHighShelf) > 0.5f ? kFiltHighShelf : kFiltPeak, kFiltLowpass };
    s.stageHz = { param (SkyID::eqLoCutFreq), param (SkyID::eqLowFreq), param (SkyID::eqMidFreq),
                  param (SkyID::eqHighFreq), param (SkyID::eqHiCutFreq) };
    s.stageQ = { 0.7071067811865476, param (SkyID::eqLowQ), param (SkyID::eqMidQ), param (SkyID::eqHighQ), 0.7071067811865476 };
    s.stageDb = { 0.0, param (SkyID::eqLowGain), param (SkyID::eqMidGain), param (SkyID::eqHighGain), 0.0 };
    return s;
}

float SkyloomProcessor::getEffectivePredelayMs() const
{
    if (param (ParamID::predelaySync) > 0.5f)
    {
        const int note = jlimit (0, kNumNoteValues - 1, roundToInt (param (ParamID::predelayNote)));
        return (float) jlimit (0.0, 2000.0, kNoteValues[note].quarters * 60000.0 / std::max (20.0, bpm.load()));
    }
    return param (ParamID::predelay);
}

float SkyloomProcessor::getEffectiveDelayMs() const
{
    if (param (ParamID::delaySync) > 0.5f)
    {
        const int note = jlimit (0, kNumNoteValues - 1, roundToInt (param (ParamID::delayNote)));
        return (float) jlimit (20.0, 2000.0, kNoteValues[note].quarters * 60000.0 / std::max (20.0, bpm.load()));
    }
    return param (ParamID::delayTime);
}

float SkyloomProcessor::getHallVolume() const
{
    if (! isHallOn()) return estimateHallVolume (getEffectiveDecay());
    const float pending = pendingHallVolume.load();
    return pending > 0.0f ? pending : param (ParamID::hallVolume);
}

float SkyloomProcessor::getHallAbsorption() const
{
    if (! isHallOn()) return eyringAbsorption (getHallVolume(), getEffectiveDecay());
    const float pending = pendingHallAbsorption.load();
    return pending > 0.0f ? pending : param (ParamID::hallAbsorption);
}

float SkyloomProcessor::getEffectiveDecay() const
{
    if (! isHallOn())
    {
        const float pending = pendingDecay.load();
        return pending > 0.0f ? pending : param (ParamID::decay);
    }
    const auto range = apvts.getParameter (ParamID::decay)->getNormalisableRange();
    return jlimit (range.start, range.end, eyringRt60 (getHallVolume(), getHallAbsorption()));
}

DistanceModel SkyloomProcessor::makeDistanceModel (bool distanceOn) const
{
    DistanceModel m;
    m.rt60 = getEffectiveDecay();
    m.volume = getHallVolume();
    m.micDistance = param (ParamID::distMic);
    m.sourceWidth = param (ParamID::distWidth);
    if (distanceOn)
    {
        const float pending = pendingDistance.load();
        m.distance = pending > 0.0f ? pending : param (ParamID::distance);
        m.referenceDistance = distanceReference.load();
    }
    else
    {
        m.distance = m.referenceDistance = computeReferenceDistance (m.rt60, m.volume);
    }
    return m;
}

DirectSettings SkyloomProcessor::readDirectSettings() const
{
    DirectSettings d;
    if (handbackPending.load())
    {
        d.mix = pendingDirect[0]; d.highsDb = pendingDirect[1]; d.airDb = pendingDirect[2];
        d.width = pendingDirect[3]; d.delayMs = pendingDirect[4]; d.gapMs = pendingDirect[5];
        return d;
    }
    d.mix = (float) mixToRatioMix (param (ParamID::mix) * 0.01);
    d.highsDb = param (ParamID::directHighs);
    d.airDb = param (ParamID::directAir);
    d.width = 1.0f;
    d.delayMs = param (ParamID::directDelay);
    d.gapMs = param (ParamID::directGap);
    return d;
}

SkyloomProcessor::DistanceState SkyloomProcessor::makeDistanceState (bool distanceOn, bool withReadouts) const
{
    DistanceState ds;
    ds.model = makeDistanceModel (distanceOn);
    ds.result = computeDistance (ds.model);
    ds.direct = readDirectSettings();
    if (distanceOn)
        ds.direct = applyDistance (ds.direct, ds.result);
    if (! withReadouts) return ds;

    ds.firstReflectionMs = irOnsetMs.load() + ds.direct.gapMs;
    const float energy = crossfeedOn() ? irMidEnergy.load() : irMidEnergyDiagonal.load();
    const float mix = ds.direct.mix;
    ds.criticalDistance = ds.result.criticalDistance;
    if (mix >= 1.0f)
        ds.drrDb = -99.0f;
    else if (mix <= 0.0f || energy <= 1.0e-9f)
        ds.drrDb = 99.0f;
    else
    {
        ds.drrDb = Decibels::gainToDecibels ((1.0f - mix) / mix) - 10.0f * std::log10 (energy);
        const float offset = ds.drrDb - barronDrrDb (ds.model.distance, ds.model.rt60, ds.result.volume);
        ds.criticalDistance = distanceForDrr (-offset, ds.model.rt60, ds.result.volume);
    }
    return ds;
}

float SkyloomProcessor::computeReferenceDistance (float rt60, float volume) const
{
    const float mix = (float) mixToRatioMix (param (ParamID::mix) * 0.01);
    const auto range = apvts.getParameter (ParamID::distance)->getNormalisableRange();
    if (mix <= 0.001f) return range.start;
    if (mix >= 0.999f) return range.end;
    const float energy = std::max (1.0e-9f, crossfeedOn() ? irMidEnergy.load() : irMidEnergyDiagonal.load());
    const float drr = Decibels::gainToDecibels ((1.0f - mix) / mix) - 10.0f * std::log10 (energy);
    return jlimit (range.start, range.end, distanceForDrr (drr, rt60, volume));
}

DesignParams SkyloomProcessor::readDesignParams() const
{
    DesignParams d;
    d.decay = getEffectiveDecay();
    d.decayMode = (DecayMode) jlimit (0, (int) DecayMode::Original, roundToInt (param (ParamID::decayMode)));
    d.predelayMs = getEffectivePredelayMs();
    d.offsetMs = param (ParamID::irOffset);
    d.earlyDb = param (ParamID::early);
    d.lateDb = param (ParamID::late);
    d.vlfDb = 0.0f;
    d.erRolloffHz = param (ParamID::erRolloff);
    d.lateRolloffHz = param (ParamID::lateRolloff);
    d.delayMs = getEffectiveDelayMs();
    d.delayDb = param (ParamID::delayLevel);
    d.lowFreq = param (ParamID::lowFreq);
    d.lowMult = param (ParamID::lowMult);
    d.highFreq = param (ParamID::highFreq);
    d.highMult = param (ParamID::highMult);
    d.smooth = param (ParamID::smooth) * 0.01f;
    d.splitLate = lateLayout() >= 1;
    d.strandCount = weaveAllowed.load() && ! lowCpu.load() ? WeaveClock::kTails - 1 : 0;
    return d;
}

bool SkyloomProcessor::lateDuckActive() const
{
    return (DuckMode) roundToInt (param (SkyID::duckMode)) == DuckMode::Late && param (ParamID::duckAmount) >= 0.05f;
}

int SkyloomProcessor::lateLayout() const
{
    return lateDuckActive() ? 1 : 0;
}

void SkyloomProcessor::requestRebuild()
{
    lastRequestMs = Time::getMillisecondCounterHiRes();
    rebuildRequested = true;
    if (builder != nullptr)
        builder->trigger();
}

bool SkyloomProcessor::loadPlanes (const std::shared_ptr<const BuiltIR>& built)
{
    auto abort = [this] { return abortBuild.load() || builder->threadShouldExit(); };
    const int np = (int) planes.size();
    if (np == 1)
        return planes.front()->engine.loadIR (built, abort);
    std::vector<std::thread> jobs;
    std::atomic<bool> ok { true };
    for (int p = 0; p < np; ++p)
        jobs.emplace_back ([this, p, &built, &abort, &ok] {
            auto& pl = *planes[(size_t) p];
            const auto& P = lay.planes[(size_t) p];
            std::shared_ptr<const BuiltIR> ir = built;
            if (p > 0)
            {
                if (pl.derivedFrom != built || pl.derived == nullptr)
                {
                    auto d = decorrelateIR (*built, 0x5eed0000LL + 7919LL * p);
                    pl.derived = P.mono() ? monoIR (*d) : std::shared_ptr<const BuiltIR> (d);
                    pl.derivedFrom = built;
                }
                ir = pl.derived;
            }
            else if (P.mono())
                ir = monoIR (*built);
            if (! pl.engine.loadIR (ir, abort)) ok = false;
        });
    for (auto& j : jobs) j.join();
    return ok.load();
}

void SkyloomProcessor::buildNow()
{
    std::lock_guard<std::mutex> lk (buildMutex);
    if (! prepared) return;

    building = true;
    struct Reset { std::atomic<bool>& b; ~Reset() { b = false; } } reset { building };

    const double sr = convolutionRate.load();
    auto setStatusMessage = [this] (const String& m, bool loading) {
        { const ScopedLock sl (statusLock); status.message = m; status.loading = loading; }
        triggerAsyncUpdate();
    };

    String id;
    bool ls = false;
    { const ScopedLock sl (statusLock); id = presetId; ls = usingCaptures(); }
    const auto& lib = shared->getLibrary (ls);
    if (lib.find (id) == nullptr)
    {
        const auto fallback = shared->getDefaultProgramId (ls);
        if (fallback.isEmpty())
        {
            setStatusMessage ("Impulse responses not found", false);
            return;
        }
        userPresetChange = true;
        id = fallback;
        const ScopedLock sl (statusLock);
        presetId = id;
    }
    const auto* program = lib.find (id);
    const auto route = routing();
    const auto* levels = ls ? shared->levelsFor (*program) : nullptr;
    const String sourceId = id + (route == Routing::MonoToStereo ? " ms" : "");

    auto dp = readDesignParams();
    const bool captures = program->hasCaptures() && dp.strandCount > 0;
    const bool quick = captures && ! isNonRealtime()
                       && Time::getMillisecondCounterHiRes() - lastRequestMs.load() < kSettleMs + 40.0;
    upgradePending = quick;
    if (quick)
        dp.strandCount = 0;
    auto usable = [&] (const std::shared_ptr<SourceIR>& s) {
        return s != nullptr && s->presetId == sourceId && std::abs (s->sampleRate - sr) < 0.5 && (quick || ! captures || s->takesLoaded);
    };

    if (! usable (source))
    {
        std::shared_ptr<SourceIR> loaded;
        for (auto& recent : recentSources)
            if (usable (recent))
                loaded = recent;
        if (loaded == nullptr)
        {
            setStatusMessage ("Loading...", true);
            String error;
            loaded = loadProgram (*program, route, sr, error, ! quick, levels);
            if (loaded == nullptr)
            {
                setStatusMessage (error, false);
                return;
            }
        }
        if (source != nullptr)
        {
            recentSources.erase (std::remove (recentSources.begin(), recentSources.end(), loaded), recentSources.end());
            recentSources.erase (std::remove (recentSources.begin(), recentSources.end(), source), recentSources.end());
            recentSources.insert (recentSources.begin(), source);
            if (recentSources.size() > kRecentSources) recentSources.resize (kRecentSources);
        }
        source = loaded;
        const ScopedLock sl (statusLock);
        status.presetName = program->name;
        status.category = program->category;
        status.number = program->number;
        status.nativeRT = loaded->nativeRT;
        status.fileRate = loaded->fileRate;
    }

    const int pattern = roundToInt (param (ParamID::erPattern));
    const String patternProgram = pattern > 0 ? shared->getErPatternProgramId (pattern, ls) : String();
    const String patternId = patternProgram.isEmpty() ? String() : patternProgram + (route == Routing::MonoToStereo ? " ms" : "");
    if (patternId.isEmpty())
        patternSource.reset();
    else if (patternSource == nullptr || patternSource->presetId != patternId || std::abs (patternSource->sampleRate - sr) > 0.5)
    {
        String error;
        if (const auto* p = lib.find (patternProgram))
            patternSource = loadProgram (*p, route, sr, error, false, ls ? shared->levelsFor (*p) : nullptr);
    }

    const bool presetChanged = userPresetChange.exchange (false);
    if (presetChanged && ! shared->isKept (ParamGroup::Decay) && ! isHallOn())
    {
        auto* decayParam = apvts.getParameter (ParamID::decay);
        const float native = jlimit (0.2f, 30.0f, source->nativeRT);
        dp.decay = decayParam->convertFrom0to1 (decayParam->convertTo0to1 (native));
        { const ScopedLock sl (statusLock); pendingNativeDecay = dp.decay; }
    }

    if (getCurrentIR() != nullptr && dp == lastBuiltParams && sourceId == lastBuiltSource
        && patternId == lastBuiltPattern && std::abs (lastBuiltRate - sr) < 0.5)
    {
        setStatusMessage ({}, false);
        return;
    }

    std::shared_ptr<const BuiltIR> built;
    for (auto& recent : recentBuilds)
        if (recent.sourceId == sourceId && recent.patternId == patternId && std::abs (recent.rate - sr) < 0.5 && recent.params == dp)
            built = recent.ir;
    if (built == nullptr)
    {
        built = designIR (*source, patternSource.get(), dp);
        if (underSamplingActive.load())
        {
            auto trimmed = std::make_shared<BuiltIR> (*built);
            constexpr int cut = HalfbandFilter::kDelay / 2;
            std::vector<std::array<std::vector<float>, 4>*> sets { &trimmed->ch, &trimmed->late, &trimmed->variant };
            for (auto* group : { &trimmed->chStrands, &trimmed->lateStrands })
                for (auto& w : *group) sets.push_back (&w);
            for (auto* set : sets)
                for (auto& c : *set)
                    if (! c.empty())
                        c.erase (c.begin(), c.begin() + std::min ((int) c.size() - 1, cut));
            built = trimmed;
        }
    }
    if (! loadPlanes (built))
        return;
    if (auto previous = std::find_if (recentBuilds.begin(), recentBuilds.end(), [&] (auto& r) { return r.ir == built; });
        previous != recentBuilds.end())
        recentBuilds.erase (previous);
    recentBuilds.insert (recentBuilds.begin(), { sourceId, patternId, sr, dp, built });
    if (recentBuilds.size() > kRecentBuilds) recentBuilds.resize (kRecentBuilds);

    silenceLimit = (int64) ((built->length() / built->sampleRate + 2.0 * ConvolutionEngine::kCrossfadeSeconds)
                            * currentSampleRate.load());
    irMidEnergy = built->midEnergy;
    irMidEnergyDiagonal = built->midEnergyDiagonal;

    irOnsetMs = built->onsetMs;
    lastBuiltParams = dp;
    lastBuiltSource = sourceId;
    lastBuiltPattern = patternId;
    lastBuiltRate = sr;
    {
        const ScopedLock sl (statusLock);
        status.hasIR = true;
        status.message = {};
        status.loading = false;
    }
    triggerAsyncUpdate();
}

bool SkyloomProcessor::waitUntilIdle (int timeoutMs)
{
    const auto end = Time::getMillisecondCounter() + (uint32) timeoutMs;
    while (Time::getMillisecondCounter() < end)
    {
        if (! rebuildRequested.load() && ! building.load() && ! upgradePending.load())
            return true;
        builder->trigger();
        Thread::sleep (2);
    }
    return false;
}

void SkyloomProcessor::handleAsyncUpdate()
{
    if (modesChanged.exchange (false) && prepared.load() && currentSampleRate.load() > 0.0)
    {
        suspendProcessing (true);
        prepareToPlay (currentSampleRate.load(), hostBlockSize);
        suspendProcessing (false);
    }

    float pending = -1.0f;
    {
        const ScopedLock sl (statusLock);
        std::swap (pending, pendingNativeDecay);
    }
    if (pending > 0.0f)
        if (auto* p = apvts.getParameter (ParamID::decay))
            p->setValueNotifyingHost (p->convertTo0to1 (pending));

    float distance = pendingDistance.load();
    if (distance > 0.0f)
    {
        if (auto* p = apvts.getParameter (ParamID::distance))
            p->setValueNotifyingHost (p->convertTo0to1 (distance));
        pendingDistance.compare_exchange_strong (distance, -1.0f);
    }
    if (handbackPending.load())
    {
        const std::pair<const char*, float> values[] = {
            { ParamID::mix, (float) ratioMixToMix (pendingDirect[0].load()) * 100.0f }, { ParamID::directHighs, pendingDirect[1].load() },
            { ParamID::directAir, pendingDirect[2].load() },
            { ParamID::directDelay, pendingDirect[4].load() }, { ParamID::directGap, pendingDirect[5].load() } };
        for (auto [pid, v] : values)
            if (auto* p = apvts.getParameter (pid))
                p->setValueNotifyingHost (p->convertTo0to1 (v));
        handbackPending = false;
    }

    float decay = pendingDecay.load();
    if (decay > 0.0f)
    {
        if (auto* p = apvts.getParameter (ParamID::decay))
            p->setValueNotifyingHost (p->convertTo0to1 (decay));
        pendingDecay.compare_exchange_strong (decay, -1.0f);
    }

    float volume = pendingHallVolume.load(), absorption = pendingHallAbsorption.load();
    if (volume > 0.0f && absorption > 0.0f)
    {
        apvts.getParameter (ParamID::hallVolume)->setValueNotifyingHost (apvts.getParameter (ParamID::hallVolume)->convertTo0to1 (volume));
        apvts.getParameter (ParamID::hallAbsorption)->setValueNotifyingHost (apvts.getParameter (ParamID::hallAbsorption)->convertTo0to1 (absorption));
        pendingHallVolume.compare_exchange_strong (volume, -1.0f);
        pendingHallAbsorption.compare_exchange_strong (absorption, -1.0f);
    }
    sendChangeMessage();
}

void SkyloomProcessor::parameterChanged (const String& id, float value)
{
    if (id == ParamID::distOn && value > 0.5f && ! restoringState.load())
    {
        const auto model = getDistanceModel();
        const float reference = computeReferenceDistance (model.rt60, model.volume);
        distanceReference = reference;
        pendingDistance = reference;
        triggerAsyncUpdate();
    }
    else if (id == ParamID::distOn && value < 0.5f && ! restoringState.load())
    {
        const auto d = makeDistanceState (true, false).direct;
        const float values[] = { d.mix, d.highsDb, d.airDb, d.width, d.delayMs, d.gapMs };
        for (size_t i = 0; i < pendingDirect.size(); ++i)
            pendingDirect[i] = values[i];
        handbackPending = true;
        triggerAsyncUpdate();
    }
    if (id == ParamID::hallOn && value > 0.5f && ! restoringState.load())
    {
        const float decay = param (ParamID::decay);
        const auto absorptionRange = apvts.getParameter (ParamID::hallAbsorption)->getNormalisableRange();
        const float volume = estimateHallVolume (decay);
        pendingHallAbsorption = jlimit (absorptionRange.start, absorptionRange.end, eyringAbsorption (volume, decay));
        pendingHallVolume = volume;
        triggerAsyncUpdate();
    }
    else if (id == ParamID::hallOn && value < 0.5f && ! restoringState.load())
    {
        const auto range = apvts.getParameter (ParamID::decay)->getNormalisableRange();
        pendingDecay = jlimit (range.start, range.end, eyringRt60 (param (ParamID::hallVolume), param (ParamID::hallAbsorption)));
        triggerAsyncUpdate();
    }
    if (isIRParameter (id))
        requestRebuild();
    if (id == ParamID::duckAmount || id == SkyID::duckMode)
    {
        const int layout = lateLayout();
        if (requestedLateLayout.exchange (layout) != layout)
            requestRebuild();
    }
}

void SkyloomProcessor::selectPreset (const String& id, bool userAction)
{
    {
        const ScopedLock sl (statusLock);
        presetId = id;
    }
    if (userAction)
    {
        resetParameters();
        userPresetChange = true;
    }
    requestRebuild();
    sendChangeMessage();
}

void SkyloomProcessor::setUseCaptures (bool on)
{
    if (! shared->hasCaptures() || on == usingCaptures()) return;
    const auto& from = library();
    const auto& to = shared->getLibrary (on);
    String target = shared->getDefaultProgramId (on);
    if (const auto* current = from.find (getPresetId()))
        for (const auto& p : to.getPrograms())
            if (p.category == current->category && p.name == current->name) { target = p.id; break; }
    {
        const ScopedLock sl (statusLock);
        wantCaptures = on;
        presetId = target;
    }
    resetParameters();
    userPresetChange = true;
    requestRebuild();
    sendChangeMessage();
    updateHostDisplay (ChangeDetails().withProgramChanged (true));
}

void SkyloomProcessor::resetParameters()
{
    applyParameters (ValueTree (apvts.state.getType()), shared->getKeptGroups(), true);
}

void SkyloomProcessor::applyParameters (const ValueTree& tree, GroupMask keep, bool skipDecay)
{
    const bool keepSpace = (keep & groupBit (ParamGroup::Space)) != 0;
    const float decayInEffect = (keep & groupBit (ParamGroup::Decay)) != 0 && ! keepSpace && isHallOn()
                                    ? getEffectiveDecay() : -1.0f;
    const float mixInEffect = (keep & groupBit (ParamGroup::Output)) != 0 && ! keepSpace && isDistanceOn()
                                  ? (float) ratioMixToMix (makeDistanceState (true, false).direct.mix) * 100.0f : -1.0f;
    const bool keepMix = keepSpace && isDistanceOn();

    pendingDistance = -1.0f;
    pendingHallVolume = -1.0f;
    pendingHallAbsorption = -1.0f;
    pendingDecay = -1.0f;
    handbackPending = false;
    restoringState = true;
    auto setTo = [] (RangedAudioParameter& rp, float value) {
        if (rp.getValue() != value) rp.setValueNotifyingHost (value);
    };
    for (auto* prm : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
        {
            if ((keep & groupBit (groupOf (rp->paramID))) != 0) continue;
            if ((skipDecay && (rp->paramID == ParamID::decay || rp->paramID == ParamID::decayMode))
                || (keepMix && rp->paramID == ParamID::mix)) continue;
            if (skipDecay && (rp->paramID == SkyID::input || isSurroundParameter (rp->paramID))) continue;
            const auto child = tree.getChildWithProperty ("id", rp->paramID);
            const float value = child.isValid() ? rp->convertTo0to1 ((float) child.getProperty ("value"))
                                                : rp->getDefaultValue();
            setTo (*rp, value);
        }
    if (decayInEffect > 0.0f)
        if (auto* p = apvts.getParameter (ParamID::decay))
            setTo (*p, p->convertTo0to1 (decayInEffect));
    if (mixInEffect >= 0.0f)
        if (auto* p = apvts.getParameter (ParamID::mix))
            setTo (*p, p->convertTo0to1 (mixInEffect));
    restoringState = false;
}

void SkyloomProcessor::selectPresetByOffset (int delta)
{
    const auto& programs = library().getPrograms();
    const int num = (int) programs.size();
    if (num == 0) return;
    int idx = library().indexOf (getPresetId());
    idx = ((idx < 0 ? 0 : idx + delta) % num + num) % num;
    selectPreset (programs[(size_t) idx].id, true);
}

String SkyloomProcessor::getPresetId() const
{
    const ScopedLock sl (statusLock);
    return presetId;
}

SkyloomProcessor::Status SkyloomProcessor::getStatus() const
{
    const ScopedLock sl (statusLock);
    auto s = status;
    s.loading = s.loading || rebuildRequested.load() || building.load();
    s.lowCpu = lowCpuActive.load();
    s.halfRate = underSamplingActive.load();
    s.decayMode = roundToInt (param (ParamID::decayMode));
    return s;
}

int SkyloomProcessor::getNumPrograms()
{
    return std::max (1, (int) library().getPrograms().size());
}

int SkyloomProcessor::getCurrentProgram()
{
    return std::max (0, library().indexOf (getPresetId()));
}

void SkyloomProcessor::setCurrentProgram (int index)
{
    const auto& programs = library().getPrograms();
    if (isPositiveAndBelow (index, (int) programs.size()) && programs[(size_t) index].id != getPresetId())
        selectPreset (programs[(size_t) index].id, true);
}

const String SkyloomProcessor::getProgramName (int index)
{
    const auto& programs = library().getPrograms();
    if (isPositiveAndBelow (index, (int) programs.size()))
    {
        const auto& p = programs[(size_t) index];
        return p.category + " " + String (p.number).paddedLeft ('0', 2) + " " + p.name;
    }
    return "Default";
}

void SkyloomProcessor::applyStateTree (const ValueTree& tree)
{
    const auto id = tree.getProperty ("presetId").toString();
    if (id.isNotEmpty())
        wantCaptures = id.startsWith ("LS/");
    else
        wantCaptures = tree.hasProperty ("captures") ? (bool) tree.getProperty ("captures") : shared->hasCaptures();
    distanceReference = (float) tree.getProperty ("distanceReference", 8.0);
    applyParameters (tree, 0, false);
    {
        const ScopedLock sl (statusLock);
        presetId = id.isNotEmpty() ? id : shared->getDefaultProgramId (usingCaptures());
        pendingNativeDecay = -1.0f;
    }
    userPresetChange = false;
    requestRebuild();
    sendChangeMessage();
}

void SkyloomProcessor::getStateInformation (MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetId", getPresetId(), nullptr);
    state.setProperty ("captures", wantCaptures.load(), nullptr);
    state.setProperty ("version", JucePlugin_VersionString, nullptr);
    state.setProperty ("distanceReference", distanceReference.load(), nullptr);
    state.setProperty ("lowCpu", lowCpu.load(), nullptr);
    state.setProperty ("underSampling", underSampling.load(), nullptr);
    state.setProperty ("theme", theme.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void SkyloomProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto tree = ValueTree::fromXml (*xml);
            setLowCpu ((bool) tree.getProperty ("lowCpu", false));
            setUnderSampling ((bool) tree.getProperty ("underSampling", false));
            theme = jlimit (0, 6, (int) tree.getProperty ("theme", 0));
            applyStateTree (tree);
        }
}

AudioProcessorEditor* SkyloomProcessor::createEditor()
{
    return new SkyloomEditor (*this);
}
}

#if ! SKYLOOM7_DEVTOOL
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new skyloom::SkyloomProcessor();
}
#endif
