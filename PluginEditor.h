#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

//==============================================================================
/** Simple editor in the spirit of the C-Vox display: two big knobs
    (Attenuation, Ambience), a Noise/Room switch, a bypass button, and a
    live display showing the input spectrum, the noise estimate, and how
    much reduction is being applied. Nothing else — noise reduction only. */
class NuVoxEditor : public juce::AudioProcessorEditor,
                    private juce::Timer
{
public:
    explicit NuVoxEditor (NuVoxProcessor& p);
    ~NuVoxEditor() override = default;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void timerCallback() override { repaint(); }

    NuVoxProcessor& processor;

    juce::Slider attenuationSlider, ambienceSlider;
    juce::Label attenuationLabel, ambienceLabel, titleLabel;
    juce::TextButton noiseButton { "Noise" }, roomButton { "Room" }, bypassButton { "Bypass" };

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    std::unique_ptr<SliderAttachment> attenuationAttachment, ambienceAttachment;
    std::unique_ptr<ButtonAttachment> bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NuVoxEditor)
};
