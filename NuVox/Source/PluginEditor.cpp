#include "PluginEditor.h"

//==============================================================================
NuVoxEditor::NuVoxEditor (NuVoxProcessor& p)
    : AudioProcessorEditor (&p), processor (p)
{
    setSize (520, 360);

    titleLabel.setText ("NuVox — Vocal Noise & Ambience Reduction", juce::dontSendNotification);
    titleLabel.setFont (juce::FontOptions (17.0f, juce::Font::bold));
    titleLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (titleLabel);

    auto setupKnob = [this] (juce::Slider& s, juce::Label& l, const juce::String& name)
    {
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 18);
        addAndMakeVisible (s);
        l.setText (name, juce::dontSendNotification);
        l.setJustificationType (juce::Justification::centred);
        l.attachToComponent (&s, false);
        addAndMakeVisible (l);
    };
    setupKnob (attenuationSlider, attenuationLabel, "Attenuation");
    setupKnob (ambienceSlider, ambienceLabel, "Ambience");

    attenuationAttachment.reset (new SliderAttachment (processor.parameters, "attenuation", attenuationSlider));
    ambienceAttachment.reset (new SliderAttachment (processor.parameters, "ambience", ambienceSlider));

    noiseButton.setClickingTogglesState (true);
    roomButton.setClickingTogglesState (true);
    noiseButton.setRadioGroupId (7);
    roomButton.setRadioGroupId (7);
    noiseButton.setToggleState (true, juce::dontSendNotification);
    noiseButton.onClick = [this] { if (noiseButton.getToggleState()) processor.modeParam->store (0.0f); };
    roomButton.onClick  = [this] { if (roomButton.getToggleState())  processor.modeParam->store (1.0f); };
    addAndMakeVisible (noiseButton);
    addAndMakeVisible (roomButton);

    bypassButton.setClickingTogglesState (true);
    addAndMakeVisible (bypassButton);
    bypassAttachment.reset (new ButtonAttachment (processor.parameters, "bypass", bypassButton));

    startTimerHz (24);
}

void NuVoxEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    titleLabel.setBounds (area.removeFromTop (26));
    auto display = area.removeFromTop (110);
    juce::ignoreUnused (display); // painted in paint()
    auto controls = area;
    auto knobArea = controls.removeFromTop (150);
    attenuationSlider.setBounds (knobArea.removeFromLeft (150).withSizeKeepingCentre (130, 130));
    ambienceSlider.setBounds (knobArea.removeFromRight (150).withSizeKeepingCentre (130, 130));
    auto row = controls.removeFromTop (32);
    noiseButton.setBounds (row.removeFromLeft (90));
    roomButton.setBounds (row.removeFromLeft (90).translated (8, 0));
    bypassButton.setBounds (row.removeFromRight (100));
}

void NuVoxEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff14161a));

    // Display area: input spectrum (grey), noise estimate (gold),
    // applied reduction (drawn as the gap shading under the curve).
    auto display = getLocalBounds().reduced (12).withY (38).withHeight (110);
    g.setColour (juce::Colour (0xff1e2229));
    g.fillRoundedRectangle (display.toFloat(), 6.0f);
    g.setColour (juce::Colour (0xff3a4150));
    g.drawRoundedRectangle (display.toFloat(), 6.0f, 1.0f);

    auto& reducer = processor.getReducer (0);
    const auto& mag = reducer.getLastMagnitudes();
    const auto& noise = reducer.getNoiseEstimate();
    const auto& gains = reducer.getLastGains();

    const float w = (float) display.getWidth();
    const float h = (float) display.getHeight();
    const float x0 = (float) display.getX();
    const float y0 = (float) display.getY();

    auto toDbY = [&] (float v)
    {
        float db = juce::Decibels::gainToDecibels (v, -70.0f);
        return y0 + h - ((db + 70.0f) / 70.0f) * h;
    };

    // Only draw up to ~12 kHz worth of bins for a vocal-focused display.
    const int maxBin = NoiseReducer::numBins / 2;

    juce::Path inputPath, noisePath;
    bool started = false;
    for (int b = 1; b < maxBin; ++b)
    {
        float frac = std::log ((float) b) / std::log ((float) maxBin);
        float x = x0 + frac * w;
        float scaledMag = mag[(size_t) b] / (float) NoiseReducer::fftSize;
        float yIn = toDbY (scaledMag);
        float yNoise = toDbY (noise[(size_t) b] / (float) NoiseReducer::fftSize);
        if (! started) { inputPath.startNewSubPath (x, yIn); noisePath.startNewSubPath (x, yNoise); started = true; }
        else { inputPath.lineTo (x, yIn); noisePath.lineTo (x, yNoise); }
        juce::ignoreUnused (gains);
    }
    g.setColour (juce::Colour (0xff8b93a3));
    g.strokePath (inputPath, juce::PathStrokeType (1.4f));
    g.setColour (juce::Colour (0xffd4a017));
    g.strokePath (noisePath, juce::PathStrokeType (1.4f));

    g.setColour (juce::Colour (0xff8b93a3));
    g.setFont (11.0f);
    g.drawText ("grey: your vocal + room      gold: noise NuVox is tracking",
                display.withY (display.getBottom() - 16).withHeight (14),
                juce::Justification::centredLeft, false);
}
