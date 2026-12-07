#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
NuVoxProcessor::NuVoxProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "PARAMETERS", createParameterLayout())
{
    attenuationParam = parameters.getRawParameterValue ("attenuation");
    ambienceParam    = parameters.getRawParameterValue ("ambience");
    modeParam        = parameters.getRawParameterValue ("mode");
    bypassParam      = parameters.getRawParameterValue ("bypass");
}

juce::AudioProcessorValueTreeState::ParameterLayout NuVoxProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "attenuation", 1 }, "Attenuation",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
        AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "ambience", 1 }, "Ambience",
        NormalisableRange<float> (0.0f, 100.0f, 0.1f), 25.0f,
        AudioParameterFloatAttributes().withLabel ("%")));

    params.push_back (std::make_unique<AudioParameterChoice> (
        ParameterID { "mode", 1 }, "Mode",
        StringArray { "Noise", "Room" }, 0));

    params.push_back (std::make_unique<AudioParameterBool> (
        ParameterID { "bypass", 1 }, "Bypass", false));

    return { params.begin(), params.end() };
}

void NuVoxProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    for (auto& r : reducers)
        r.prepare (sampleRate);
    setLatencySamples (reducers[0].getLatencySamples());
}

bool NuVoxProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out)
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void NuVoxProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const float att = (attenuationParam != nullptr) ? attenuationParam->load() * 0.01f : 0.5f;
    const float amb = (ambienceParam != nullptr)    ? ambienceParam->load() * 0.01f    : 0.25f;
    const bool room = (modeParam != nullptr) && modeParam->load() > 0.5f;
    const bool bypass = (bypassParam != nullptr) && bypassParam->load() > 0.5f;

    const int numCh = std::min (buffer.getNumChannels(), 2);
    if (bypass)
        return;

    for (int ch = 0; ch < numCh; ++ch)
    {
        reducers[(size_t) ch].setParameters (att, amb, room);
        reducers[(size_t) ch].processBlock (buffer.getWritePointer (ch), buffer.getNumSamples());
    }
}

juce::AudioProcessorEditor* NuVoxProcessor::createEditor()
{
    return new NuVoxEditor (*this);
}

void NuVoxProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    if (auto state = parameters.copyState(); state.isValid())
        if (auto xml = state.createXml())
            copyXmlToBinary (*xml, destData);
}

void NuVoxProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (parameters.state.getType()))
            parameters.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NuVoxProcessor();
}
