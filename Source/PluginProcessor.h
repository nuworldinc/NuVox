#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include "NoiseReducer.h"
#include "GateExpander.h"
#include "Compressor.h"
#include "FiveBandEQ.h"
#include "Limiter.h"

//==============================================================================
/**
    NuVox — vocal noise & ambience reduction (working name, Sonny's pick pending).

    Noise reduction ONLY, per Sonny's scope call: Attenuation, Ambience,
    Noise/Room mode, Bypass. No other effects.
*/
class NuVoxProcessor : public juce::AudioProcessor
{
public:
    NuVoxProcessor();
    ~NuVoxProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState parameters;
    NoiseReducer& getReducer (int channel) { return reducers[(size_t) juce::jlimit (0, 1, channel)]; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    std::atomic<float>* attenuationParam = nullptr;
    std::atomic<float>* ambienceParam = nullptr;
    std::atomic<float>* modeParam = nullptr;
    std::atomic<float>* bypassParam = nullptr;
    std::atomic<float>* humModeParam = nullptr;
    std::atomic<float>* gateOnParam=nullptr; std::atomic<float>* gateModeParam=nullptr; std::atomic<float>* gateThresholdParam=nullptr; std::atomic<float>* gateDepthGateParam=nullptr; std::atomic<float>* gateDepthExpParam=nullptr; std::atomic<float>* gateAttackParam=nullptr; std::atomic<float>* gateHoldParam=nullptr; std::atomic<float>* gateReleaseParam=nullptr;
    std::atomic<float>* compOnParam=nullptr; std::atomic<float>* compThresholdParam=nullptr; std::atomic<float>* compRatioParam=nullptr; std::atomic<float>* compAttackParam=nullptr; std::atomic<float>* compReleaseParam=nullptr; std::atomic<float>* compMakeupParam=nullptr;
    std::atomic<float>* eqOnParam=nullptr;
    std::array<std::atomic<float>*,5> eqFreqParam{}, eqGainParam{}, eqOnBandParam{};
    std::array<std::atomic<float>*,3> eqQParam{};
    std::atomic<float>* outputGainParam=nullptr;
    std::atomic<float>* limiterOnParam=nullptr; std::atomic<float>* limiterCeilingParam=nullptr;
    // v1.1.0 SECTION BYPASS additions (Victor): one automatable bool per
    // section, default false (not bypassed), saved/restored via APVTS.
    //   bypassNR  -- Noise Reduction + Hum together (one section; hum lives
    //                inside NoiseReducer)
    //   bypassGate-- Gate / Expander
    //   bypassComp-- Tube Compressor (incl. its makeup gain)
    //   bypassEQ  -- 5-band EQ (all five bands together)
    //   bypassOut -- OUTPUT GAIN ONLY. It does NOT bypass the limiter: the
    //                limiter sits after the gain stage, keeps its own
    //                limiterOn switch, and still caps the signal when
    //                bypassOut is engaged. See processBlock.
    std::atomic<float>* bypassNRParam=nullptr; std::atomic<float>* bypassGateParam=nullptr;
    std::atomic<float>* bypassCompParam=nullptr; std::atomic<float>* bypassEQParam=nullptr;
    std::atomic<float>* bypassOutParam=nullptr;
    // v1.2 FLAVOR SELECTORS (Victor): one APVTS AudioParameterChoice per
    // section in this build -- flavorComp and flavorEQ only (Marcus's v1.2
    // call: NO selectors on NR/Gate/Limiter). APPEND-ONLY: the choice
    // indexes are stored by hosts as numbers; flavors may be appended in
    // future versions but never reordered or removed. Default 0 in both =
    // the verified current behaviour (Studio Tube / Clean), which is what
    // keeps old sessions and the all-default render bit-identical.
    std::atomic<float>* flavorCompParam=nullptr; std::atomic<float>* flavorEQParam=nullptr;
    std::atomic<float> limiterGR {0.0f}, limiterPeakGR {0.0f};
    float getLimiterGRDb() const { return limiterGR.load(); }
    float getLimiterPeakGRDb() const { return limiterPeakGR.load(); }
    bool getLimiterOn() const { return lastLimiterOn; }
    // meters (audio thread writes, editor reads)
    std::atomic<float> meterLevel[2] {0.0f,0.0f};
    std::atomic<float> meterPeak[2] {0.0f,0.0f};
    std::atomic<bool> clipLatch {false};
    std::atomic<float> compGR {0.0f}, gateGR {0.0f};
    // ReSpec Item 6: live NR readout mirror (paint-only; editor reads it)
    std::atomic<float> nrReductionDb {0.0f};
    float getNrReductionDb() const { return nrReductionDb.load(); }
    // Live Analyzer (Dec 8): per-bin NR reduction curve from reducer 0 --
    // the same snapshot the numeric readout is the mean of (one source of
    // truth). Paint-only.
    bool getNoiseFloorDb (std::array<float, NoiseReducer::numBins>& out) { return reducers[0].getNoiseFloorDb (out); }
    // Live Analyzer (Dec 8): post-EQ spectrum tap (channel 0, copy only).
    // Audio thread writes via pushAnalyzerTap(); the editor drains on its
    // timer. Lock-free, drop-on-full, no allocation, no DSP interaction.
    static constexpr int analyzerFifoSize = 16384;
    void pushAnalyzerTap (const float* data, int n)
    {
        int s1, n1, s2, n2;
        analyzerFifo.prepareToWrite (n, s1, n1, s2, n2);
        if (n1 > 0) std::memcpy (analyzerBuf.data() + (size_t) s1, data, (size_t) n1 * sizeof (float));
        if (n2 > 0) std::memcpy (analyzerBuf.data() + (size_t) s2, data + n1, (size_t) n2 * sizeof (float));
        analyzerFifo.finishedWrite (n1 + n2);
    }
    int drainAnalyzerTap (float* dst, int maxN)
    {
        int s1, n1, s2, n2;
        analyzerFifo.prepareToRead (maxN, s1, n1, s2, n2);
        if (n1 > 0) std::memcpy (dst, analyzerBuf.data() + (size_t) s1, (size_t) n1 * sizeof (float));
        if (n2 > 0) std::memcpy (dst + n1, analyzerBuf.data() + (size_t) s2, (size_t) n2 * sizeof (float));
        analyzerFifo.finishedRead (n1 + n2);
        return n1 + n2;
    }
    float getCompGRDb() const { return compGR.load(); }
    float getGateGRDb() const { return gateGR.load(); }
    float getOutputLevelDb(int ch) const { float v=meterLevel[(size_t)juce::jlimit(0,1,ch)].load(); return v<=0? -60.0f: juce::Decibels::gainToDecibels(v,-60.0f); }
    float getPeakHoldDb(int ch) const { float v=meterPeak[(size_t)juce::jlimit(0,1,ch)].load(); return v<=0? -60.0f: juce::Decibels::gainToDecibels(v,-60.0f); }
    bool getClip() const { return clipLatch.load(); }
    void clearClip(){ clipLatch.store(false); for(auto &p:meterPeak) p.store(0.0f); }
    FiveBandEQ& getEQ(int ch){ return eqs[(size_t)juce::jlimit(0,1,ch)]; }
    int getDetectedHum() { return reducers[0].getDetectedHum(); }

private:
    //==========================================================================
    // v1.1.0 SECTION BYPASS fade (Victor, per Duke's verification spec §2.1):
    // a 10 ms raised-cosine (half-Hann) equal-gain crossfade weight.
    //   value(t) = from + (to - from) * (0.5 - 0.5*cos(pi * t)), t: 0 -> 1
    // over exactly kFadeSamples (480 @ 48 kHz). The weight is the WET weight
    // for sections 1-4 (1 = section fully in, 0 = fully bypassed) and the
    // GAIN weight for section 5 (1 = output gain applied, 0 = unity gain;
    // the limiter is downstream of the gain and is never part of this fade).
    // The fade advances one step per SAMPLE, so it is block-size
    // independent; a parameter change is picked up at the first sample of
    // the block in which the new value is first seen (hosts deliver
    // parameter changes at block granularity; the render harness splits
    // blocks at the toggle sample, making toggles sample-accurate there).
    // At settle (pos == len) the weight is pinned to exactly 0.0f or 1.0f,
    // so a settled bypass is mathematically transparent (dry * 1 + wet * 0)
    // and a settled active section is the unmodified base path.
    struct BypassFade
    {
        static constexpr int kFadeSamples = 480; // 10 ms @ 48 kHz
        float cur = 1.0f;    // current weight (starts "in": not bypassed)
        float from = 1.0f, to = 1.0f;
        int pos = kFadeSamples; // >= len means settled
        void init (bool bypassed) { cur = from = to = bypassed ? 0.0f : 1.0f; pos = kFadeSamples; }
        void setTarget (bool bypassed)
        {
            const float t = bypassed ? 0.0f : 1.0f;
            if (t == to) return;
            from = cur; to = t; pos = 0;
        }
        float next()
        {
            if (pos < kFadeSamples)
            {
                ++pos;
                if (pos >= kFadeSamples) { cur = to; }
                else {
                    const float t = (float) pos / (float) kFadeSamples;
                    const float h = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
                    cur = from + (to - from) * h;
                }
            }
            return cur;
        }
        bool isDry() const { return pos >= kFadeSamples && cur == 0.0f; }
        bool isWet() const { return pos >= kFadeSamples && cur == 1.0f; }
    };
    // Per-channel fades for sections 1-4 (stereo-linked by construction:
    // both channels advance in lockstep on the same parameter).
    std::array<BypassFade, 2> fadeNR, fadeGate, fadeComp, fadeEQ;
    BypassFade fadeOut; // single (the gain stage is stereo in one loop)
    //==========================================================================
    // v1.2 COMP FLAVOR fade (Victor): BypassFade generalised from wet/dry
    // to old->new (feasibility SS3). 20 ms raised-cosine (960 samples --
    // GR trajectories differ more than a bypass toggle, so the blend is
    // longer than the house 10 ms; Duke's starting point in the
    // feasibility doc). w is the weight of the NEW flavor; during the fade
    // the compressor dual-renders (Compressor::processSampleFade) with its
    // shared detector running once. At settle the weight pins to exactly
    // 1 and the settled path is the single-model code path again. A fade
    // re-targets from its current weight rather than restarting (reverse
    // if the user flips back, snap-complete + fresh fade for a third
    // flavor) -- automation spam cannot restart it from zero.
    // The EQ flavor fade lives inside FiveBandEQ (parallel banks, 10 ms).
    struct FlavorFade
    {
        static constexpr int kFadeSamples = 960; // 20 ms @ 48 kHz
        int from = 0, to = 0;
        float wFrom = 1.0f, wTo = 1.0f, cur = 1.0f; // weight of 'to'
        int pos = kFadeSamples; // >= len means settled
        void init (int f) { from = to = f; wFrom = wTo = cur = 1.0f; pos = kFadeSamples; }
        void start (int f, int t) { from = f; to = t; wFrom = 0.0f; wTo = 1.0f; cur = 0.0f; pos = 0; }
        void reverse()
        {
            const int nf = to; to = from; from = nf;
            wFrom = 1.0f - cur; wTo = 1.0f; cur = wFrom; pos = 0;
        }
        void snapTo (int t) { from = to; to = t; wFrom = 0.0f; wTo = 1.0f; cur = 0.0f; pos = 0; }
        float next()
        {
            if (pos < kFadeSamples)
            {
                ++pos;
                if (pos >= kFadeSamples) { cur = wTo; }
                else {
                    const float t = (float) pos / (float) kFadeSamples;
                    const float h = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::pi * t);
                    cur = wFrom + (wTo - wFrom) * h;
                }
            }
            return cur;
        }
        bool active() const { return pos < kFadeSamples; }
    };
    std::array<FlavorFade, 2> fadeFlavorComp;
    std::array<int, 2> compFlavorRendered { 0, 0 }; // flavor actually rendering per channel
    int compFlavorTarget = 0;
    // NR bypass dry path: the dry signal must be delayed by the reducer's
    // own latency so engaging B-NR never time-slips the audio (Duke §2.1)
    // and reported latency never changes (Duke §2.3). Ring size is set in
    // prepareToPlay from reducers[0].getLatencySamples().
    std::array<std::vector<float>, 2> nrDryDelay;
    std::array<int, 2> nrDryPos { 0, 0 };
    // Live Analyzer (Dec 8): spectrum tap FIFO (audio writes, editor reads)
    juce::AbstractFifo analyzerFifo { analyzerFifoSize };
    std::array<float, analyzerFifoSize> analyzerBuf {};
    std::array<NoiseReducer, 2> reducers;
    std::array<GateExpander, 2> gates;
    std::array<Compressor, 2> comps;
    std::array<FiveBandEQ, 2> eqs;
    StereoLimiter limiter;
    bool lastLimiterOn = true;
    long peakHoldCounter = 0;
    float outGainSmooth = 1.0f;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NuVoxProcessor)
};
