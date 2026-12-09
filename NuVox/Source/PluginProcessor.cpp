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
    humModeParam = parameters.getRawParameterValue ("humMode");
    gateOnParam=parameters.getRawParameterValue("gateOn"); gateModeParam=parameters.getRawParameterValue("gateMode"); gateThresholdParam=parameters.getRawParameterValue("gateThreshold"); gateDepthGateParam=parameters.getRawParameterValue("gateDepthGate"); gateDepthExpParam=parameters.getRawParameterValue("gateDepthExp"); gateAttackParam=parameters.getRawParameterValue("gateAttack"); gateHoldParam=parameters.getRawParameterValue("gateHold"); gateReleaseParam=parameters.getRawParameterValue("gateRelease");
    compOnParam=parameters.getRawParameterValue("compOn"); compThresholdParam=parameters.getRawParameterValue("compThreshold"); compRatioParam=parameters.getRawParameterValue("compRatio"); compAttackParam=parameters.getRawParameterValue("compAttack"); compReleaseParam=parameters.getRawParameterValue("compRelease"); compMakeupParam=parameters.getRawParameterValue("compMakeup");
    eqOnParam=parameters.getRawParameterValue("eqOn"); outputGainParam=parameters.getRawParameterValue("outputGain");
    limiterOnParam=parameters.getRawParameterValue("limiterOn"); limiterCeilingParam=parameters.getRawParameterValue("limiterCeiling");
    for(int i=0;i<5;++i){ auto s=juce::String(i+1); eqFreqParam[(size_t)i]=parameters.getRawParameterValue("eqBand"+s+"Freq"); eqGainParam[(size_t)i]=parameters.getRawParameterValue("eqBand"+s+"Gain"); eqOnBandParam[(size_t)i]=parameters.getRawParameterValue("eqBand"+s+"On"); if(i>=1&&i<=3) eqQParam[(size_t)(i-1)]=parameters.getRawParameterValue("eqBand"+s+"Q"); }
}

juce::AudioProcessorValueTreeState::ParameterLayout NuVoxProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { "attenuation", 1 }, "Attenuation",
        // User requirement (Dec 7): fine low-end control -- the knob is the
        // "how much NR" leveler, and light settings must be easy to dial in.
        // Skew 0.5 puts the value 25 at the knob's centre point: the first
        // half of the knob's travel covers 0-25% (fine, graduated steps for
        // a gentle touch), the second half covers 25-100%. The parameter
        // VALUE at any displayed number is unchanged (50 still means 50 and
        // drives the DSP exactly as before), so all bench values at
        // Att 20/30/70/100 are unaffected -- only the knob feel changes.
        NormalisableRange<float> (0.0f, 100.0f, 0.1f, 0.5f), 30.0f, // Marcus-approved change (Dec 8): default 50 -> 30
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
    params.push_back (std::make_unique<AudioParameterChoice> (ParameterID{"humMode",1},"Hum", StringArray{"Off","Auto","60","50"}, 1));
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"gateOn",1},"Gate On", false));
    params.push_back (std::make_unique<AudioParameterChoice> (ParameterID{"gateMode",1},"Gate Mode", StringArray{"Expander","Gate"}, 0));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"gateThreshold",1},"Gate Threshold", NormalisableRange<float>(-70.0f,-10.0f,0.1f), -45.0f, AudioParameterFloatAttributes().withLabel("dB")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"gateDepthGate",1},"Gate Range", NormalisableRange<float>(0.0f,40.0f,0.1f), 20.0f /* Marcus-approved change (Dec 8): Gate Range 0-60/default 30 -> 0-40/default 20 */, AudioParameterFloatAttributes().withLabel("dB")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"gateDepthExp",1},"Expander Ratio", NormalisableRange<float>(1.0f,4.0f,0.05f), 2.0f, AudioParameterFloatAttributes().withLabel(":1")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"gateAttack",1},"Gate Attack", NormalisableRange<float>(0.01f,10.0f,0.01f), 0.1f, AudioParameterFloatAttributes().withLabel("ms")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"gateHold",1},"Gate Hold", NormalisableRange<float>(0.0f,500.0f,1.0f), 200.0f, AudioParameterFloatAttributes().withLabel("ms")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"gateRelease",1},"Gate Release", NormalisableRange<float>(20.0f,1000.0f,1.0f), 150.0f, AudioParameterFloatAttributes().withLabel("ms")));
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"compOn",1},"Comp On", false));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"compThreshold",1},"Comp Threshold", NormalisableRange<float>(-48.0f,0.0f,0.1f), -18.0f, AudioParameterFloatAttributes().withLabel("dB")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"compRatio",1},"Comp Ratio", NormalisableRange<float>(1.0f,10.0f,0.05f), 3.0f, AudioParameterFloatAttributes().withLabel(":1")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"compAttack",1},"Comp Attack", NormalisableRange<float>(0.1f,100.0f,0.1f), 10.0f, AudioParameterFloatAttributes().withLabel("ms")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"compRelease",1},"Comp Release", NormalisableRange<float>(50.0f,1000.0f,1.0f), 100.0f /* Marcus-approved change (Dec 8): release floor 10 -> 50 ms */, AudioParameterFloatAttributes().withLabel("ms")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"compMakeup",1},"Comp Makeup", NormalisableRange<float>(0.0f,24.0f,0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("dB")));
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"eqOn",1},"EQ On", true));
    {
        const float defFreq[5]={100.0f,300.0f,1000.0f,4000.0f,10000.0f};
        const float loFreq[5]={40.0f,100.0f,400.0f,1500.0f,4000.0f};
        const float hiFreq[5]={400.0f,800.0f,2500.0f,8000.0f,16000.0f};
        const char* names[5]={"Low","Low Mid","Mid","High Mid","High"};
        for(int i=0;i<5;++i){ auto s=String(i+1);
            params.push_back(std::make_unique<AudioParameterFloat>(ParameterID{"eqBand"+s+"Freq",1}, String(names[i])+" Freq", NormalisableRange<float>(loFreq[i],hiFreq[i],1.0f), defFreq[i], AudioParameterFloatAttributes().withLabel("Hz")));
            params.push_back(std::make_unique<AudioParameterFloat>(ParameterID{"eqBand"+s+"Gain",1}, String(names[i])+" Gain", NormalisableRange<float>(-12.0f,12.0f,0.1f), 0.0f /* Marcus-approved change (Dec 8): EQ gains +-15 -> +-12 dB */, AudioParameterFloatAttributes().withLabel("dB")));
            params.push_back(std::make_unique<AudioParameterBool>(ParameterID{"eqBand"+s+"On",1}, String(names[i])+" On", true));
            if(i>=1&&i<=3) params.push_back(std::make_unique<AudioParameterFloat>(ParameterID{"eqBand"+s+"Q",1}, String(names[i])+" Q", NormalisableRange<float>(0.5f,4.0f,0.05f), 1.0f));
        }
    }
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"limiterOn",1},"Limiter On", true));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"limiterCeiling",1},"Limiter Ceiling", NormalisableRange<float>(-6.0f,-0.3f,0.1f), -1.0f /* Marcus-approved change (Dec 8): ceiling top end 0.0 -> -0.3 dBTP */, AudioParameterFloatAttributes().withLabel("dBTP")));
    params.push_back (std::make_unique<AudioParameterFloat> (ParameterID{"outputGain",1},"Output Gain", NormalisableRange<float>(-24.0f,24.0f,0.1f), 0.0f, AudioParameterFloatAttributes().withLabel("dB")));
    return { params.begin(), params.end() };
}

void NuVoxProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    for (auto& r : reducers) r.prepare (sampleRate);
    for (auto& g : gates) g.prepare (sampleRate);
    for (auto& c : comps) c.prepare (sampleRate);
    for (auto& e : eqs) e.prepare (sampleRate);
    limiter.prepare (sampleRate);
    outGainSmooth = 1.0f;
    lastLimiterOn = (limiterOnParam==nullptr) || limiterOnParam->load()>0.5f;
    setLatencySamples (reducers[0].getLatencySamples() + (lastLimiterOn? limiter.getLatencySamples():0));
}

bool NuVoxProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out)
        return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

//==============================================================================
// LOCKED CHAIN ORDER (user, Dec 7 -- do not reorder; UI left-to-right mirrors it):
//   1) Noise Reduction (incl. Hum removal, inside NoiseReducer)
//   2) Gate / Expander
//   3) Tube Compressor (vari-mu)
//   4) EQ (5-band)
//   5) Output Gain
//   6) Limiter (LAST -- brick-wall ceiling) -> post-limiter meter tap
// processBlock below is the single place this sequence runs.
void NuVoxProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    auto loadf=[&](std::atomic<float>* p,float dflt){ return p? p->load(): dflt; };
    const float att = loadf(attenuationParam,50.0f)*0.01f;
    const float amb = loadf(ambienceParam,25.0f)*0.01f;
    const bool room = loadf(modeParam,0)>0.5f;
    const bool bypass = loadf(bypassParam,0)>0.5f;
    const int humMode = (int)std::round(loadf(humModeParam,1.0f));
    const int numCh = std::min (buffer.getNumChannels(), 2);
    if (bypass) { nrReductionDb.store (0.0f); return; }   // ReSpec Item 6.3: bypassed reads 0.0 dB
    // per-channel chain params
    bool gOn=loadf(gateOnParam,0)>0.5f; int gMode=(int)std::round(loadf(gateModeParam,0));
    bool cOn=loadf(compOnParam,0)>0.5f;
    bool eOn=loadf(eqOnParam,1)>0.5f;
    float outDb=loadf(outputGainParam,0.0f);
    float outTarget = (outDb==0.0f)?1.0f: juce::Decibels::decibelsToGain(outDb);
    double sr=getSampleRate()>0?getSampleRate():48000.0;
    float outCoeff=1.0f-std::exp(-1.0f/(0.005f*(float)sr)); // >=5ms ramp
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto& red=reducers[(size_t)ch]; red.setHumMode(humMode); red.setParameters(att,amb,room);
        auto& gt=gates[(size_t)ch]; gt.setParameters(gOn,gMode,loadf(gateThresholdParam,-45),loadf(gateDepthGateParam,20),loadf(gateDepthExpParam,2),loadf(gateAttackParam,0.1f),loadf(gateHoldParam,200),loadf(gateReleaseParam,150));
        auto& cp=comps[(size_t)ch]; cp.setParameters(cOn,loadf(compThresholdParam,-18),loadf(compRatioParam,3),loadf(compAttackParam,10),loadf(compReleaseParam,100),loadf(compMakeupParam,0));
        auto& eq=eqs[(size_t)ch]; eq.setOn(eOn);
        for(int i=0;i<5;++i){ float q=1.0f; if(i>=1&&i<=3) q=loadf(eqQParam[(size_t)(i-1)],1.0f); eq.setBand(i, loadf(eqOnBandParam[(size_t)i],1)>0.5f, loadf(eqFreqParam[(size_t)i],1000), loadf(eqGainParam[(size_t)i],0), q); }
        float* data=buffer.getWritePointer(ch); int n=buffer.getNumSamples();
        red.processBlock(data,n);
        for(int i=0;i<n;++i){ float s=data[i]; /*1 NR done above*/ s=gt.processSample(s); /*2 Gate/Exp*/ s=cp.processSample(s); /*3 Tube Comp*/ s=eq.processSample(s); /*4 EQ*/ data[i]=s; }
        if(ch==0){ gateGR.store(gates[0].getGR()); compGR.store(comps[0].getGR()); }
    }
    // ReSpec Item 6.3: publish channel 0's NR readout (same convention as the
    // spectrum display, which also governs from reducer 0).
    nrReductionDb.store (reducers[0].getNrReductionDb());
    // Live Analyzer (Dec 8): copy channel 0's post-EQ samples into the
    // analyzer FIFO for the editor's spectrum display. Copy only -- the
    // samples are read, never modified; the FIFO drops on full.
    if (numCh > 0)
        pushAnalyzerTap (buffer.getReadPointer (0), buffer.getNumSamples());
    // ---- 5) Output gain -> 6) LIMITER (stereo-linked, LAST) -> post-limiter meter ----
    bool limOn = loadf(limiterOnParam,1.0f)>0.5f;
    if(limOn!=lastLimiterOn){ lastLimiterOn=limOn; setLatencySamples(reducers[0].getLatencySamples() + (limOn? (int)std::round(0.001*getSampleRate()):0)); }
    limiter.setParameters(limOn, loadf(limiterCeilingParam,-1.0f));
    {
        int n=buffer.getNumSamples();
        float* d0=buffer.getWritePointer(0); float* d1=(numCh>1)?buffer.getWritePointer(1):nullptr;
        float peak0=0, peak1=0;
        for(int i=0;i<n;++i){
            float l=d0[i], r=d1? d1[i]:l;
            if(outDb!=0.0f){ outGainSmooth += outCoeff*(outTarget-outGainSmooth); l*=outGainSmooth; r*=outGainSmooth; }
            if(limOn) limiter.processPair(l,r);
            d0[i]=l; if(d1) d1[i]=r;
            peak0=std::max(peak0,std::abs(l)); peak1=std::max(peak1,std::abs(d1?r:l));
            if(std::abs(l)>=1.0f||std::abs(d1?r:l)>=1.0f) clipLatch.store(true);
        }
        meterLevel[0].store(peak0); meterLevel[1].store(peak1);
        for(int ch=0;ch<2;++ch){ float pk=ch==0?peak0:peak1; float prev=meterPeak[(size_t)ch].load(); if(pk>prev) meterPeak[(size_t)ch].store(pk); }
        float gr=limOn? limiter.getGR():0.0f; limiterGR.store(gr);
        float prevPk=limiterPeakGR.load();
        if(gr>prevPk){ limiterPeakGR.store(gr); peakHoldCounter=0; }
        else { peakHoldCounter+=n; if(peakHoldCounter> (long)(2.0*(getSampleRate()>0?getSampleRate():48000))) { limiterPeakGR.store(gr); peakHoldCounter=0; } }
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
