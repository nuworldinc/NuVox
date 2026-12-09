#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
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
