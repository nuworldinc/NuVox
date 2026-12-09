#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <algorithm>
#include <vector>
// Gate / downward expander (Duke spec §5). Mode 0=Expander, 1=Gate.
class GateExpander {
public:
    // ReSpec Item 4: detector-bias compensation for the Expander proportional
    // law ONLY (the Fix Item 6b 1 ms detector rise over-reads levelDb on
    // noise by ~2-3 dB). Calibrated on the noise-held G2 bench, search
    // [1.5, 3.0] in 0.25 steps -- see Victor-Build-Notes-ReSpec.md.
    static constexpr float kExpNoiseBiasDb = 2.0f;
    // ReSpec Item 4.1: both Expander-law sites factor through this helper so
    // they can never drift apart. The compensated level is used NOWHERE else:
    // state decisions, hysteresis, Hold and the breath guard keep the
    // uncompensated levelDb; Gate mode is untouched by this item.
    float expanderTargetDb (float levelDb) const
    {
        float belowAmt = threshold - (levelDb - kExpNoiseBiasDb);
        float gr = (ratio - 1.0f) * belowAmt;
        gr = std::min (gr, 60.0f);
        return -gr;
    }
    void prepare(double sr_){ sampleRate=sr_;
        // Fix Item 6b: 100 ms detector side-path delay for the breath-guard
        // slope test. Allocated here (prepare), never on the audio thread.
        envDelay.assign((size_t)std::max(1,(int)std::round(0.100*sampleRate)), 0.0f);
        reset(); }
    void reset(){ env=0; slopeEnv=0; gainDb=0; holdCounter=0; isOpen=true;
        std::fill(envDelay.begin(), envDelay.end(), 0.0f); envDelayPos=0;
        breathGuard=false; breathBelowSamples=0; closedTime=0.0f; }
    void setParameters(bool on_,int mode_,float thrDb,float rangeDb,float ratio_,float attackMs,float holdMs,float releaseMs){
        on=on_; mode=mode_; threshold=thrDb; range=rangeDb; ratio=ratio_; attack=attackMs; hold=holdMs; release=releaseMs;
    }
    float getGainReductionDb() const { return gainDb; } // negative or 0... stored as negative gain; return -gainDb? Keep: gainDb is <=0, GR positive = -gainDb
    float getGR() const { return -gainDb; }
    float processSample(float input){
        if(!on) { // still track env for smooth engage (asymmetric, Item 6b)
            float a0=std::abs(input); env += coeff(a0>env?1.0f:5.0f)*(a0-env); return input;
        }
        float a=std::abs(input);
        // Fix Item 6b(1): asymmetric detector -- rise 1.0 ms / fall 5.0 ms
        float c=coeff(a>env?1.0f:5.0f); env += c*(a-env);
        float levelDb = 20.0f*std::log10(std::max(env,1.0e-7f));
        // Fix Item 6b(2): breath guard. While closed, a rising sub-threshold
        // onset (>=6 dB rise in 100 ms, reaching >= Threshold-15) caps the
        // applied GR at 10 dB until the envelope crosses Threshold (normal
        // open) or falls back below Threshold-15 for 200 ms (close again).
        // The slope test compares a LEAKY copy of the envelope (tau 30 ms,
        // the brief's "leaky delayed copy" option): the post-NR residual in a
        // pause is spiky, and a raw-envelope slope test fires on every
        // residual spike and then never releases (env keeps revisiting
        // Threshold-15), which measured as a stuck 10 dB cap through whole
        // pauses (G7 11 dB vs 26.5 without the guard). A sustained 100 ms
        // onset (a breath) moves the leaky copy the full >=6 dB; a spike
        // does not.
        {
            slopeEnv += (1.0f-std::exp(-1.0f/(0.030f*(float)sampleRate)))*(env-slopeEnv);
            float delayedEnv = envDelay.empty()? slopeEnv : envDelay[(size_t)envDelayPos];
            if(!envDelay.empty()){ envDelay[(size_t)envDelayPos]=slopeEnv; envDelayPos=(envDelayPos+1)%(int)envDelay.size(); }
            float delayedDb = 20.0f*std::log10(std::max(delayedEnv,1.0e-7f));
            float slopeDb = 20.0f*std::log10(std::max(slopeEnv,1.0e-7f));
            // "Closed state" (brief 6b): the gate must actually BE closed, not
            // merely closing -- Gate mode: >=20 dB of GR already applied (a
            // step-onset from silence crosses Threshold-15 within ~1 ms, long
            // before the gate has closed, and must not trip the guard or held
            // sub-threshold levels (G2) would sit capped at 10 dB forever);
            // Expander: any applied reduction (its closed GR is proportional).
            bool closedNow = (mode==1) ? (gainDb <= -20.0f) : (gainDb < -0.5f);
            // The guard arms only from a SETTLED closed state (>=250 ms
            // continuously closed): a held sub-threshold level switched on
            // from silence (the G2 bench) "rises" through the slope window
            // while the gate is still closing, and must not arm the guard or
            // it sits capped at 10 dB forever. A breath in a real pause
            // arrives after seconds of closed gate and arms instantly.
            if(closedNow) closedTime += 1.0f/(float)sampleRate; else closedTime = 0.0f;
            if(closedNow && closedTime >= 0.25f && !breathGuard && (slopeDb-delayedDb)>=6.0f && levelDb >= threshold-15.0f){
                breathGuard=true; breathBelowSamples=0;
            }
            if(breathGuard){
                if(levelDb >= threshold){ breathGuard=false; breathBelowSamples=0; }
                else if(levelDb < threshold-15.0f){
                    if(++breathBelowSamples > (int)(0.200*sampleRate)){ breathGuard=false; breathBelowSamples=0; }
                } else breathBelowSamples=0;
            }
        }
        float targetDb=0.0f;
        bool below=false;
        if(isOpen){
            if(levelDb < threshold-3.0f){ below=true; }
            else if(levelDb < threshold){ /* hysteresis zone: stay open */ }
        } else {
            if(levelDb >= threshold){ isOpen=true; holdCounter=(int)(hold*0.001*sampleRate); }
            else below=true;
        }
        if(isOpen && below){
            if(holdCounter>0){ --holdCounter; targetDb=0.0f; }
            else {
                // start closing
                if(mode==1){ targetDb=-range; }
                else { targetDb = expanderTargetDb (levelDb); }
                // don't flip isOpen for expander proportional? Keep state: mark closed when fully below close thresh
                if(levelDb < threshold-3.0f) isOpen=false;
            }
        } else if(isOpen){
            holdCounter=(int)(hold*0.001*sampleRate); targetDb=0.0f;
        } else {
            // closed
            if(mode==1) targetDb=-range;
            else { targetDb = expanderTargetDb (levelDb); }
        }
        // breath guard cap (Item 6b): partial-open, GR capped at 10 dB
        if(breathGuard && targetDb < -10.0f) targetDb = -10.0f;
        // smoothing
        if(mode==1 && !isOpen || (mode==1 && targetDb<gainDb)){
            // linear ramp for gate closing over Release, opening over Attack
            if(targetDb<gainDb){ float step = range / std::max(1.0f,(float)(release*0.001*sampleRate)); gainDb=std::max(targetDb,gainDb-step); }
            else if(targetDb>gainDb){ float step = range / std::max(1.0f,(float)(attack*0.001*sampleRate)); gainDb=std::min(targetDb,gainDb+step); }
        } else {
            float tau = (targetDb>gainDb)? attack : release; if(tau<=0) tau=0.1f;
            float cc = 1.0f-std::exp(-1.0f/((tau*0.001f)*(float)sampleRate));
            gainDb += cc*(targetDb-gainDb);
        }
        float g=std::pow(10.0f,gainDb/20.0f);
        return input*g;
    }
    void processBlock(float* d,int n){ for(int i=0;i<n;++i) d[i]=processSample(d[i]); }
private:
    float coeff(float ms) const { return 1.0f-std::exp(-1.0f/((ms*0.001f)*(float)sampleRate)); }
    double sampleRate=48000; bool on=false; int mode=0; float threshold=-45, range=30, ratio=2, attack=0.1f, hold=200, release=150;
    float env=0, slopeEnv=0, gainDb=0; int holdCounter=0; bool isOpen=true;
    // Fix Item 6b state: detector side-path delay ring + breath guard
    std::vector<float> envDelay; int envDelayPos=0;
    bool breathGuard=false; int breathBelowSamples=0; float closedTime=0.0f;
};
