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
    bypassNRParam=parameters.getRawParameterValue("bypassNR"); bypassGateParam=parameters.getRawParameterValue("bypassGate"); bypassCompParam=parameters.getRawParameterValue("bypassComp"); bypassEQParam=parameters.getRawParameterValue("bypassEQ"); bypassOutParam=parameters.getRawParameterValue("bypassOut");
    flavorCompParam=parameters.getRawParameterValue("flavorComp"); flavorEQParam=parameters.getRawParameterValue("flavorEQ");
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
    // v1.1.0 SECTION BYPASSES (Victor): automatable bools, default false
    // (not bypassed), persisted via APVTS state. bypassOut bypasses the
    // OUTPUT GAIN ONLY -- the limiter keeps its own limiterOn switch and
    // is never bypassed by bypassOut (see processBlock).
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"bypassNR",1},"Bypass NR+Hum", false));
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"bypassGate",1},"Bypass Gate", false));
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"bypassComp",1},"Bypass Comp", false));
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"bypassEQ",1},"Bypass EQ", false));
    params.push_back (std::make_unique<AudioParameterBool> (ParameterID{"bypassOut",1},"Bypass Output Gain", false));
    // v1.2 FLAVOR SELECTORS (Victor): appended at the END of the layout
    // (append-only rule -- see PluginProcessor.h). Default index 0 in both
    // = the verified current behaviour, so a state blob saved by any
    // earlier build (which has no flavor entries) loads at defaults and
    // sounds exactly as before.
    params.push_back (std::make_unique<AudioParameterChoice> (ParameterID{"flavorComp",1},"Comp Flavor", StringArray{"Studio Tube","Optical Smooth","Fast Punch","Gentle Level"}, 0));
    params.push_back (std::make_unique<AudioParameterChoice> (ParameterID{"flavorEQ",1},"EQ Flavor", StringArray{"Clean","Vintage Shelf","Proportional-Q","Wide Musical"}, 0));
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
    // v1.1.0 SECTION BYPASS: initialise every fade SETTLED at the current
    // parameter value, so a render/session that starts with a bypass
    // engaged is transparent from sample 0 (no fade-in from wet), and one
    // that starts with none engaged is the exact base path.
    {
        auto loadb=[&](std::atomic<float>* p){ return p && p->load()>0.5f; };
        for (int ch=0; ch<2; ++ch) {
            fadeNR[(size_t)ch].init (loadb(bypassNRParam));
            fadeGate[(size_t)ch].init (loadb(bypassGateParam));
            fadeComp[(size_t)ch].init (loadb(bypassCompParam));
            fadeEQ[(size_t)ch].init (loadb(bypassEQParam));
            // NR dry-path delay ring, sized to the reducer's own latency
            const int lat = reducers[(size_t)ch].getLatencySamples();
            nrDryDelay[(size_t)ch].assign ((size_t) std::max (1, lat), 0.0f);
            nrDryPos[(size_t)ch] = 0;
        }
        fadeOut.init (loadb(bypassOutParam));
    }
    // v1.2 FLAVOR SELECTORS: settle both sections on the recalled flavor
    // instantly (no fade at prepare; shadow states start tracking from the
    // first processed sample, exactly like a fresh session).
    {
        const int fc = flavorCompParam? (int) std::round (flavorCompParam->load()) : 0;
        const int fe = flavorEQParam? (int) std::round (flavorEQParam->load()) : 0;
        compFlavorTarget = fc;
        for (int ch=0; ch<2; ++ch) {
            comps[(size_t)ch].setFlavor (fc);
            fadeFlavorComp[(size_t)ch].init (fc);
            compFlavorRendered[(size_t)ch] = fc;
            eqs[(size_t)ch].setFlavorImmediate (fe);
        }
    }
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
    // v1.1.0 SECTION BYPASS targets (Victor): read once per block; each
    // section's BypassFade picks a change up at the first sample of this
    // block and crossfades over 10 ms (raised cosine, per-sample).
    const bool bNR   = loadf(bypassNRParam,0)>0.5f;
    const bool bGate = loadf(bypassGateParam,0)>0.5f;
    const bool bComp = loadf(bypassCompParam,0)>0.5f;
    const bool bEQ   = loadf(bypassEQParam,0)>0.5f;
    const bool bOut  = loadf(bypassOutParam,0)>0.5f;
    // v1.2 FLAVOR targets (Victor): read once per block. A comp flavor
    // change starts / re-targets each channel's FlavorFade in the channel
    // loop below; an EQ flavor change is handed to FiveBandEQ, whose
    // internal parallel-bank fade advances per sample.
    const int fComp = (int) std::round (loadf(flavorCompParam,0.0f));
    const int fEQ   = (int) std::round (loadf(flavorEQParam,0.0f));
    const bool compFlavorChanged = (fComp != compFlavorTarget);
    if (compFlavorChanged) compFlavorTarget = fComp;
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
        auto& cp=comps[(size_t)ch]; cp.setParameters(cOn,loadf(compThresholdParam,-18),loadf(compRatioParam,3),loadf(compAttackParam,10),loadf(compReleaseParam,100),loadf(compMakeupParam,0)); cp.setFlavor(fComp);
        auto& eq=eqs[(size_t)ch]; eq.setOn(eOn); eq.setFlavor(fEQ);
        for(int i=0;i<5;++i){ float q=1.0f; if(i>=1&&i<=3) q=loadf(eqQParam[(size_t)(i-1)],1.0f); eq.setBand(i, loadf(eqOnBandParam[(size_t)i],1)>0.5f, loadf(eqFreqParam[(size_t)i],1000), loadf(eqGainParam[(size_t)i],0), q); }
        float* data=buffer.getWritePointer(ch); int n=buffer.getNumSamples();
        // ---- 1) NR + Hum, with per-section bypass (v1.1.0) ----------------
        // The reducer ALWAYS runs on the input (its adaptive state keeps
        // tracking, so re-engaging lands on a settled state), and the dry
        // path is the input delayed by the reducer's own latency, so the
        // crossfade is time-aligned and reported latency never changes.
        // Settled states take the exact base path (wet) or a pure delay
        // copy (dry) -- no arithmetic on the samples in either case.
        auto& fNR=fadeNR[(size_t)ch]; fNR.setTarget(bNR);
        if (fNR.isWet())
        {
            // The dry delay ring must be fed EVERY sample in every state:
            // it is the bypass dry path, and if it starved while wet, a
            // fade would crossfade toward stale samples instead of the
            // latency-aligned input. (Feed-and-discard here.)
            auto& ring0=nrDryDelay[(size_t)ch]; int rp0=nrDryPos[(size_t)ch];
            const int rsz0=(int)ring0.size();
            for(int i=0;i<n;++i){ ring0[(size_t)rp0]=data[i]; rp0=(rp0+1)%rsz0; }
            nrDryPos[(size_t)ch]=rp0;
            red.processBlock(data,n);
        }
        else if (fNR.isDry())
        {
            auto& ring=nrDryDelay[(size_t)ch]; int rp=nrDryPos[(size_t)ch];
            const int rsz=(int)ring.size();
            // feed the reducer for state tracking, on a scratch copy
            float scratch[4096];
            for(int i0=0;i0<n;i0+=4096){ int m=std::min(4096,n-i0); std::memcpy(scratch,data+i0,(size_t)m*sizeof(float)); red.processBlock(scratch,m); }
            for(int i=0;i<n;++i){ float in=data[i]; float out=ring[(size_t)rp]; ring[(size_t)rp]=in; rp=(rp+1)%rsz; data[i]=out; }
            nrDryPos[(size_t)ch]=rp;
        }
        else
        {
            // mid-fade: capture dry (latency-aligned) BEFORE the reducer
            // overwrites the buffer, then crossfade wet/dry per sample.
            // (Chunked so any host block size is safe with fixed stack use.)
            float dryBuf[1024];
            auto& ring=nrDryDelay[(size_t)ch]; int rp=nrDryPos[(size_t)ch];
            const int rsz=(int)ring.size();
            for(int i0=0;i0<n;i0+=1024){ int m=std::min(1024,n-i0);
                for(int i=0;i<m;++i){ float in=data[i0+i]; dryBuf[i]=ring[(size_t)rp]; ring[(size_t)rp]=in; rp=(rp+1)%rsz; }
                red.processBlock(data+i0,m);
                for(int i=0;i<m;++i){ float w=fNR.next(); float wet=data[i0+i]; data[i0+i]=dryBuf[i]*(1.0f-w)+wet*w; } }
            nrDryPos[(size_t)ch]=rp;
        }
        // ---- 2) Gate -> 3) Comp -> 4) EQ, per-sample with bypass fades ----
        // Every DSP stage always runs (state keeps tracking its input,
        // Duke spec SS2.2); the fade crossfades the stage's wet output
        // against its dry input. Settled wet = the exact base calls;
        // settled dry skips the (identity) mix arithmetic entirely.
        auto& fG=fadeGate[(size_t)ch]; auto& fC=fadeComp[(size_t)ch]; auto& fE=fadeEQ[(size_t)ch];
        fG.setTarget(bGate); fC.setTarget(bComp); fE.setTarget(bEQ);
        // v1.2 comp flavor fade management: start / reverse / snap on a
        // target change (see FlavorFade). The fade advances per sample in
        // compCall below, in BOTH bypass branches, so the incoming flavor
        // keeps tracking even while the section is bypassed (a flavor
        // change made while bypassed is fully settled when the section
        // re-engages -- feasibility SS2.2).
        auto& fF=fadeFlavorComp[(size_t)ch];
        if (compFlavorChanged) {
            if (fF.active() && fComp == fF.from) fF.reverse();
            else if (fF.active()) fF.snapTo (fComp);
            else fF.start (compFlavorRendered[(size_t)ch], fComp);
        }
        auto compCall=[&](float s)->float{
            if (fF.active()){ float w=fF.next(); float r=cp.processSampleFade(s, fF.from, fF.to, w); if(!fF.active()) compFlavorRendered[(size_t)ch]=fF.to; return r; }
            return cp.processSample(s);
        };
        const bool gSettled=fG.isWet()||fG.isDry(), cSettled=fC.isWet()||fC.isDry(), eSettled=fE.isWet()||fE.isDry();
        if (gSettled && cSettled && eSettled)
        {
            const bool gw=fG.isWet(), cw=fC.isWet(), ew=fE.isWet();
            for(int i=0;i<n;++i){ float s=data[i];
                if(gw) s=gt.processSample(s); else (void)gt.processSample(s);
                if(cw) s=compCall(s); else (void)compCall(s);
                if(ew) s=eq.processSample(s); else (void)eq.processSample(s);
                data[i]=s; }
        }
        else
        {
            for(int i=0;i<n;++i){ float s=data[i];
                { float dry=s; float wet=gt.processSample(s); float w=fG.next(); s = fG.isDry()? dry : (fG.isWet()? wet : dry*(1.0f-w)+wet*w); }
                { float dry=s; float wet=compCall(s); float w=fC.next(); s = fC.isWet()? wet : (fC.isDry()? dry : dry*(1.0f-w)+wet*w); }
                { float dry=s; float wet=eq.processSample(s); float w=fE.next(); s = fE.isWet()? wet : (fE.isDry()? dry : dry*(1.0f-w)+wet*w); }
                data[i]=s; }
        }
        if(ch==0){ gateGR.store(gates[0].getGR()); compGR.store(comps[0].getGR()); }
    }
    // ReSpec Item 6.3: publish channel 0's NR readout (same convention as the
    // spectrum display, which also governs from reducer 0).
    // v1.1.0: with B-NR engaged the readout reads 0.0 dB (same rule as the
    // global bypass); other sections' bypasses never force it (Duke SS2.2).
    nrReductionDb.store (bNR ? 0.0f : reducers[0].getNrReductionDb());
    // Live Analyzer (Dec 8): copy channel 0's post-EQ samples into the
    // analyzer FIFO for the editor's spectrum display. Copy only -- the
    // samples are read, never modified; the FIFO drops on full.
    if (numCh > 0)
        pushAnalyzerTap (buffer.getReadPointer (0), buffer.getNumSamples());
    // ---- 5) Output gain -> 6) LIMITER (stereo-linked, LAST) -> post-limiter meter ----
    // v1.1.0 B-OUT (bypassOut): crossfades the GAIN ITSELF to unity with the
    // same 10 ms raised-cosine law (Duke SS2.1: for the output section,
    // ramping the gain to unity is the correct form -- there is no separate
    // dry path). The LIMITER IS NOT BYPASSED by bypassOut: it stays exactly
    // where it always was, after the gain, under its own limiterOn switch,
    // and still caps the (unity-gain) signal when bypassOut is engaged.
    // The editor pill for this section is labelled to say exactly that.
    // Effective gain per sample: gEff = (1-w)*1.0 + w*outGainSmooth, where
    // w is fadeOut's weight (1 = gain fully in, 0 = fully bypassed). At
    // w == 1 gEff == outGainSmooth exactly (base path, bit-identical); at
    // w == 0 gEff == 1.0f exactly (sample * 1.0f is an exact no-op).
    bool limOn = loadf(limiterOnParam,1.0f)>0.5f;
    if(limOn!=lastLimiterOn){ lastLimiterOn=limOn; setLatencySamples(reducers[0].getLatencySamples() + (limOn? (int)std::round(0.001*getSampleRate()):0)); }
    limiter.setParameters(limOn, loadf(limiterCeilingParam,-1.0f));
    fadeOut.setTarget(bOut);
    {
        int n=buffer.getNumSamples();
        float* d0=buffer.getWritePointer(0); float* d1=(numCh>1)?buffer.getWritePointer(1):nullptr;
        float peak0=0, peak1=0;
        for(int i=0;i<n;++i){
            float l=d0[i], r=d1? d1[i]:l;
            const float wOut=fadeOut.next();
            if(outDb!=0.0f || wOut<1.0f){
                outGainSmooth += outCoeff*(outTarget-outGainSmooth);
                const float gEff=(1.0f-wOut)*1.0f + wOut*outGainSmooth;
                l*=gEff; r*=gEff;
            }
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
