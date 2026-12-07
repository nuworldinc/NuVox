#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "NoiseReducer.h"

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

private:
    std::array<NoiseReducer, 2> reducers;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NuVoxProcessor)
};
