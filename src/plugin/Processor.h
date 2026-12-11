// Skyloom 7 - true stereo convolution reverb
// Copyright (C) 2026 chmaha, GPL-3.0-or-later
// Processor adapted from Concert7 (Philip Schopen, GPL-3.0-or-later)

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include "Params.h"
#include "Shared.h"
#include "dsp/ConvolutionEngine.h"
#include "dsp/Distance.h"
#include "dsp/Halfband.h"
#include "dsp/IRDesigner.h"
#include "dsp/PostProcessing.h"
#include "skyloom/Post.h"
#include "skyloom/Surround.h"

namespace skyloom
{
class SkyloomProcessor : public juce::AudioProcessor,
                         public juce::ChangeBroadcaster,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater
{
public:
    SkyloomProcessor();
    ~SkyloomProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return kPluginName; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    Shared& getShared() { return *shared; }

    void selectPreset (const juce::String& programId, bool userAction);
    // LiquidSonics captures or Samplicity, per instance (LS when found)
    bool usingCaptures() const { return wantCaptures.load() && shared->hasCaptures(); }
    const Library& library() const { return shared->getLibrary (usingCaptures()); }
    void setUseCaptures (bool on);
    void selectPresetByOffset (int delta);
    juce::String getPresetId() const;

    struct Status
    {
        juce::String presetName, category;
        int number = 0;
        juce::String message;
        bool loading = false;
        bool hasIR = false;
        float nativeRT = 0.0f;
        int fileRate = 0;
        bool lowCpu = false, halfRate = false;
        int decayMode = 0;
    };
    Status getStatus() const;
    std::shared_ptr<const concert7::BuiltIR> getCurrentIR() const { return planes.empty() ? nullptr : planes.front()->engine.getActiveIR(); }

    concert7::PeakMeter inMeterL, inMeterR, outMeterL, outMeterR, wetMeter, vlfMeter;
    std::array<concert7::PeakMeter, kNumRows> inRowMeter, outRowMeter;
    std::atomic<int> outputChannels { 2 }, rowMask { 0 };
    int numPlanes() const { return (int) planes.size(); }
    std::atomic<int> theme { 0 };
    float getDuckReductionDb() const { return ducker.getGainReductionDb(); }

    static constexpr int kLowCpuBlock = 4096;
    bool isLowCpu() const { return lowCpu.load(); }
    void setLowCpu (bool on);
    void setWeaveForChecks (bool on);
    bool isUnderSampling() const { return underSampling.load(); }
    void setUnderSampling (bool on);

    bool waitUntilIdle (int timeoutMs);

    float getEffectivePredelayMs() const;
    float getEffectiveDelayMs() const;

    bool isHallOn() const { return param (concert7::ParamID::hallOn) > 0.5f; }
    float getEffectiveDecay() const;
    float getHallVolume() const;
    float getHallAbsorption() const;

    bool isDistanceOn() const { return param (concert7::ParamID::distOn) > 0.5f; }
    concert7::DistanceModel getDistanceModel() const { return makeDistanceModel (isDistanceOn()); }

    struct DistanceState
    {
        concert7::DistanceModel model;
        concert7::DistanceResult result;
        concert7::DirectSettings direct;
        float drrDb = 0.0f;
        float criticalDistance = 0.0f;
        float firstReflectionMs = 0.0f;
    };
    DistanceState getDistanceState (bool withReadouts = true) const { return makeDistanceState (isDistanceOn(), withReadouts); }

private:
    class Builder;
    friend class Builder;

    void parameterChanged (const juce::String& id, float value) override;
    void handleAsyncUpdate() override;
    struct Plane
    {
        concert7::ConvolutionEngine engine;
        concert7::DistanceRenderer distanceRenderer;
        Post post;
        juce::AudioBuffer<float> wet, wetLate, send, dryScratch, delayed;
        juce::AudioBuffer<float> halfSend, halfWet, chunkIn, chunkOut;
        std::array<concert7::HalfbandDecimator, 2> decimators;
        std::array<concert7::HalfbandInterpolator, 2 * concert7::WetStreams::kNumStreams> interpolators;
        juce::int64 silentSamples = 0;
        int delayPos = 0;
        double trim = 1.0, width = 1.0;
        std::shared_ptr<const concert7::BuiltIR> derivedFrom, derived;
        concert7::WetStreams streams();
    };

    void convolve (Plane& plane, const float* inL, const float* inR, const concert7::WetStreams& out, int n, bool crossfeed);
    void configurePlanes (int block, int convBlock, bool chunked, bool half);
    void ensureCapacity (int n);
    bool loadPlanes (const std::shared_ptr<const concert7::BuiltIR>& built);
    void requestRebuild();
    void resetParameters();
    void applyParameters (const juce::ValueTree& tree, concert7::GroupMask keep, bool skipDecay);
    void applyStateTree (const juce::ValueTree& tree);
    void buildNow();
    concert7::DesignParams readDesignParams() const;
    int lateLayout() const;
    std::atomic<int> requestedLateLayout { -1 };
    PostSettings readPostSettings() const;
    InputMode inputMode() const { return (InputMode) juce::jlimit (0, 2, juce::roundToInt (param (SkyID::input))); }
    Routing routing() const { return inputMode() == InputMode::MonoToStereo ? Routing::MonoToStereo : Routing::TrueStereo; }
    bool crossfeedOn() const { return inputMode() != InputMode::NoCrossfeed; }
    bool lateDuckActive() const;
    float param (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    juce::SharedResourcePointer<Shared> shared;
    juce::AudioProcessorValueTreeState apvts;

    concert7::Ducker ducker;
    SurroundLayout lay;
    std::vector<std::unique_ptr<Plane>> planes;
    std::vector<SurroundEdge> edges;
    int edgeMode = -1, edgeFlags = -1;
    std::vector<std::vector<float>> hist;
    int histPos = 0, histMask = 0;
    juce::AudioBuffer<float> inBuf, dryOut, wetSum, keyBuf, duckGain;
    int capacity = 0;
    juce::SmoothedValue<float> dryGainSmooth, wetGainSmooth, gainSmooth;
    std::atomic<float> irMidEnergy { 0.0f }, irMidEnergyDiagonal { 0.0f }, irOnsetMs { 0.0f };
    std::atomic<float> distanceReference { 8.0f };
    std::atomic<float> pendingDistance { -1.0f };
    std::atomic<float> pendingHallVolume { -1.0f }, pendingHallAbsorption { -1.0f };
    std::atomic<float> pendingDecay { -1.0f };
    std::atomic<bool> restoringState { false };
    float computeReferenceDistance (float rt60, float volume) const;
    concert7::DistanceModel makeDistanceModel (bool distanceOn) const;
    DistanceState makeDistanceState (bool distanceOn, bool withReadouts) const;
    concert7::DirectSettings readDirectSettings() const;
    std::array<std::atomic<float>, 6> pendingDirect {};
    std::atomic<bool> handbackPending { false };

    std::atomic<bool> lowCpu { false }, underSampling { false }, modesChanged { false }, weaveAllowed { true };
    std::atomic<bool> lowCpuActive { false }, underSamplingActive { false }, convolutionPaused { false };
    std::atomic<double> convolutionRate { 0.0 };
    int hostBlockSize = 512;
    juce::AudioBuffer<float> delayLine;
    int chunkPos = 0;
    std::atomic<juce::int64> silenceLimit { std::numeric_limits<juce::int64>::max() };
    static constexpr float kSilence = 1.0e-5f;

    std::atomic<double> currentSampleRate { 0.0 };
    std::atomic<double> bpm { 120.0 };
    std::atomic<bool> prepared { false };

    std::unique_ptr<Builder> builder;
    std::mutex buildMutex;
    std::atomic<bool> abortBuild { false };
    std::atomic<bool> rebuildRequested { false };
    std::atomic<bool> building { false };
    // LiquidSonics captures: a change is first built from capture 1 alone, the eight captures with Weave follow
    // once nothing has changed for kSettleMs
    static constexpr double kSettleMs = 150.0;
    std::atomic<double> lastRequestMs { 0.0 };
    std::atomic<bool> upgradePending { false };
    std::atomic<bool> wantCaptures { true };
    std::atomic<bool> userPresetChange { false };

    mutable juce::CriticalSection statusLock;
    juce::String presetId;
    Status status;
    std::shared_ptr<concert7::SourceIR> source, patternSource;
    struct RecentBuild
    {
        juce::String sourceId, patternId;
        double rate = 0.0;
        concert7::DesignParams params;
        std::shared_ptr<const concert7::BuiltIR> ir;
    };
    std::vector<std::shared_ptr<concert7::SourceIR>> recentSources;
    std::vector<RecentBuild> recentBuilds;
    static constexpr size_t kRecentSources = 3, kRecentBuilds = 2;
    concert7::DesignParams lastBuiltParams;
    juce::String lastBuiltSource, lastBuiltPattern;
    double lastBuiltRate = 0.0;
    float pendingNativeDecay = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SkyloomProcessor)
};
}
