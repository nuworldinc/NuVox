#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <array>
#include <algorithm>
// 5-band parametric EQ (Duke spec §7): RBJ biquads, smoothed params.
//
// v1.2 FLAVOR SELECTOR (Victor, per Duke's flavor spec SS4 + feasibility
// SS2.4): flavorEQ is an APVTS AudioParameterChoice, APPEND-ONLY (indexes
// are stored by hosts as numbers; never reorder or remove).
//   0 = Clean (DEFAULT -- the shipped RBJ cascade below, untouched)
//   1 = Vintage Shelf (shelf shape family + boost/cut asymmetry + low-boost
//       clearing dip + small shelf-driven even-harmonic warmth)
//   2 = Proportional-Q (peaking Q rises with |gain|; shelf shoulder grows)
//   3 = Wide Musical (boosts wider, cuts narrower; shelves widen on boost)
// Switching uses the RECOMMENDED parallel-bank crossfade: two banks, the
// incoming bank is primed from the active bank's state and set to its
// target coefficients while silent, then a 10 ms raised-cosine crossfade
// (the house BypassFade law) hands over. No intermediate coefficient set
// ever renders. Knobs (freq/gain/Q/on-off, +-12 dB) stay live and unchanged
// in range under every flavor; a flavor only changes how knob values map
// to coefficients. No flavor moves knobs or adds hidden gain; every flavor
// nulls exactly at all-zero gains (bands skip to trackUnity and the
// Vintage warmth drive is gain-driven, so flat = clean, bit for bit).
struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0; double x1=0,x2=0,y1=0,y2=0;
    float process(float x){ double y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2; x2=x1;x1=x;y2=y1;y1=y; return (float)y; }
    void trackUnity(float x){ x2=x1;x1=x;y2=y1;y1=x; }
    void reset(){ x1=x2=y1=y2=0; }
    void copyStateFrom(const Biquad& o){ x1=o.x1; x2=o.x2; y1=o.y1; y2=o.y2; }
};
class FiveBandEQ {
public:
    struct BandParams { bool on=true; float freq=1000; float gainDb=0; float q=1.0f; };
    void prepare(double sr_){ sampleRate=sr_; reset(); }
    void reset(){
        for(auto &b:biquads) b.reset(); smoothed=params; coeffsDirty=true; updateCoeffs();
        for(auto &b:biquadsB) b.reset(); smoothedB=params; auxA.reset(); auxB.reset();
        flavorA=0; flavorB=0; targetFlavor=0; activeIsB=false; fading=false; fadePos=0;
        forceA=true; forceB=true; satDcA=0; satPrevA=0; satDcB=0; satPrevB=0; satEnvA=0; satEnvB=0;
    }
    void setOn(bool o){ eqOn=o; }
    bool getOn() const { return eqOn; }
    void setBand(int idx, bool on,float freq,float gainDb,float q){ if(idx<0||idx>4) return; params[(size_t)idx]={on,freq,gainDb,q}; }
    BandParams getBand(int i) const { return params[(size_t)i]; }
    //==========================================================================
    // v1.2 flavor control. setFlavor() is called by the processor once per
    // block; a change primes the silent bank and starts the 10 ms fade.
    // setFlavorImmediate() is for prepareToPlay: settle instantly, no fade.
    int getFlavor() const { return targetFlavor; }
    void setFlavorImmediate(int f){
        f=juce::jlimit(0,3,f); targetFlavor=f; fading=false;
        setBankFlavor(false, f); setBankFlavor(true, f);
    }
    void setFlavor(int f){
        f=juce::jlimit(0,3,f);
        if (f==targetFlavor) return;
        targetFlavor=f;
        if (!fading){
            primeIncoming();
            setBankFlavor(!activeIsB, f); // incoming = the NOT-active bank
            fading=true; fadePos=0;
        } else if (f == (activeIsB? flavorB : flavorA)){
            // reverse: the outgoing bank becomes the target again
            activeIsB = !activeIsB;
            fadePos = kFadeSamples - fadePos;
            primeIncoming(); // re-prime the (new) incoming from the (new) active
            setBankFlavor(!activeIsB, f);
        } else {
            // third flavor mid-fade: snap-complete the current fade, then
            // start a fresh one from the settled bank (rapid-spin guard;
            // the step is bounded by the partial fade's progress).
            activeIsB = !activeIsB; fading=false;
            primeIncoming();
            setBankFlavor(!activeIsB, f);
            fading=true; fadePos=0;
        }
    }
    static void calcCoeffs(int bandIdx, double sr, float freq,float gainDb,float q, Biquad& out){
        calcCoeffsS(bandIdx, sr, freq, gainDb, q, 1.3, out);
    }
    static void calcCoeffsS(int bandIdx, double sr, float freq,float gainDb,float q, double shelfS, Biquad& out){
        double A=std::pow(10.0,gainDb/40.0); double w0=2.0*juce::MathConstants<double>::pi*juce::jlimit(20.0,sr*0.45,(double)freq)/sr;
        double cw=std::cos(w0), sw=std::sin(w0);
        // Fix Item 5 (E3): shelf slope shelfS (both shelves, one constant,
        // 1.3 in the shipped Clean path; raised toward it from 0.7, max 1.6)
        if(bandIdx==0){ // low shelf, slope shelfS
            double alpha=sw/2.0*std::sqrt((A+1.0/A)*(1.0/shelfS-1.0)+2.0); double sqA=std::sqrt(A);
            double a0=(A+1)+(A-1)*cw+2*sqA*alpha; out.b0=A*((A+1)-(A-1)*cw+2*sqA*alpha)/a0; out.b1=2*A*((A-1)-(A+1)*cw)/a0; out.b2=A*((A+1)-(A-1)*cw-2*sqA*alpha)/a0; out.a1=-2*((A-1)+(A+1)*cw)/a0; out.a2=((A+1)+(A-1)*cw-2*sqA*alpha)/a0;
        } else if(bandIdx==4){ // high shelf, slope shelfS
            double alpha=sw/2.0*std::sqrt((A+1.0/A)*(1.0/shelfS-1.0)+2.0); double sqA=std::sqrt(A);
            double a0=(A+1)-(A-1)*cw+2*sqA*alpha; out.b0=A*((A+1)+(A-1)*cw+2*sqA*alpha)/a0; out.b1=-2*A*((A-1)+(A+1)*cw)/a0; out.b2=A*((A+1)+(A-1)*cw-2*sqA*alpha)/a0; out.a1=2*((A-1)-(A+1)*cw)/a0; out.a2=((A+1)-(A-1)*cw-2*sqA*alpha)/a0;
        } else {
            double alpha=sw/(2.0*std::max(0.1,(double)q)); double a0=1+alpha/A; out.b0=(1+alpha*A)/a0; out.b1=(-2*cw)/a0; out.b2=(1-alpha*A)/a0; out.a1=(-2*cw)/a0; out.a2=(1-alpha/A)/a0;
        }
    }
    // The flavor translation table: knob values in, effective coefficient
    // parameters out. Clean (0) is the identity (S = 1.3, as shipped).
    static void flavorMap(int flavor, int bandIdx, float freq, float gainDb, float q,
                          float& fO, float& gO, float& qO, double& sO){
        fO=freq; gO=gainDb; qO=q; sO=1.3;
        if (flavor==1){ // Vintage Shelf
            if (bandIdx==0){ // low shelf: boost and cut follow DIFFERENT laws
                if (gainDb>0.0f){ sO=0.85; fO=freq*0.90f; }        // broad lift, corner pulled down
                else if (gainDb<0.0f){ sO=1.10; fO=freq*1.15f; }  // tighter, higher cut shape
            } else if (bandIdx==4){ // high shelf broadens into sheen on boost
                if (gainDb>0.0f){ sO=0.80; }
                else if (gainDb<0.0f){ sO=1.20; fO=freq*1.05f; }
            } else {
                qO=q*0.80f; // peaking bands widen slightly, edges soften
            }
        } else if (flavor==2){ // Proportional-Q
            float ag=std::abs(gainDb);
            if (bandIdx>=1&&bandIdx<=3) qO=q*(1.0f+1.6f*ag/12.0f); // Q rises with |gain|
            else sO=std::min(1.6, 1.3*(1.0+0.35*(double)ag/12.0)); // shelf shoulder grows with gain
        } else if (flavor==3){ // Wide Musical: sign-asymmetric Q
            if (bandIdx>=1&&bandIdx<=3){
                if (gainDb>0.0f) qO=q*0.62f;                        // boosts wider
                else if (gainDb<0.0f) qO=std::min(6.0f,q*1.5f);    // cuts narrower
            } else {
                if (gainDb>0.0f) sO=1.0;                            // shelves widen for boosts
            }
        }
    }
    // Vintage Shelf aux biquad: the modelled ~200 Hz clearing dip that
    // rides with a low-shelf BOOST (Duke SS4: boost brings the dip). It is
    // part of the low band's shape family, driven by the same single gain
    // knob (honest limit from the spec: the two-knob boost+attenuate
    // interaction itself is not claimed). Unity in every other case.
    static void calcAuxCoeffs(int flavor, double sr, const BandParams& low, Biquad& out){
        out.b0=1; out.b1=0; out.b2=0; out.a1=0; out.a2=0;
        if (flavor!=1 || !low.on || low.gainDb<=0.05f) return;
        float dipGain = -std::min(2.5f, 0.22f*low.gainDb);
        float dipFreq = juce::jlimit(120.0f, 400.0f, low.freq*2.0f);
        calcCoeffsS(2, sr, dipFreq, dipGain, 0.7f, 1.3, out); // peaking formula
    }
    double magnitudeDb(double freq) const {
        double total=0; // use current target params, mapped through the target flavor
        for(int i=0;i<5;++i){ if(!params[(size_t)i].on) continue; if(std::abs(params[(size_t)i].gainDb)<0.001f) continue; Biquad b;
            if (targetFlavor==0) calcCoeffs(i,sampleRate,params[(size_t)i].freq,params[(size_t)i].gainDb,params[(size_t)i].q,b);
            else { float fO,gO,qO; double sO; flavorMap(targetFlavor,i,params[(size_t)i].freq,params[(size_t)i].gainDb,params[(size_t)i].q,fO,gO,qO,sO); calcCoeffsS(i,sampleRate,fO,gO,qO,sO,b); }
            double w=2.0*juce::MathConstants<double>::pi*freq/sampleRate; std::complex<double> z1=std::polar(1.0,-w), z2=std::polar(1.0,-2*w);
            std::complex<double> H=(b.b0+b.b1*z1+b.b2*z2)/(1.0+b.a1*z1+b.a2*z2); total+=20*std::log10(std::max(1e-9,std::abs(H))); }
        if (targetFlavor==1){ Biquad aux; calcAuxCoeffs(1,sampleRate,params[0],aux);
            if (aux.b0!=1.0 || aux.b1!=0.0){ double w=2.0*juce::MathConstants<double>::pi*freq/sampleRate; std::complex<double> z1=std::polar(1.0,-w), z2=std::polar(1.0,-2*w);
                std::complex<double> H=(aux.b0+aux.b1*z1+aux.b2*z2)/(1.0+aux.a1*z1+aux.a2*z2); total+=20*std::log10(std::max(1e-9,std::abs(H))); } }
        return total;
    }
    float processSample(float input){
        if(!eqOn){ for(auto &b:biquads) b.trackUnity(input); for(auto &b:biquadsB) b.trackUnity(input); auxA.trackUnity(input); auxB.trackUnity(input); return input; }
        if (!fading) return renderBank(activeIsB, input);
        float outOld = renderBank(activeIsB, input);
        float outNew = renderBank(!activeIsB, input);
        ++fadePos;
        if (fadePos>=kFadeSamples){ activeIsB=!activeIsB; fading=false; return outNew; }
        float t=(float)fadePos/(float)kFadeSamples;
        float w=0.5f-0.5f*std::cos(juce::MathConstants<float>::pi*t);
        return outOld*(1.0f-w)+outNew*w;
    }
    void processBlock(float* d,int n){ for(int i=0;i<n;++i) d[i]=processSample(d[i]); }
private:
    static constexpr int kFadeSamples = 480; // 10 ms @ 48 kHz, house BypassFade law
    void setBankFlavor(bool isB, int f){ if(isB){ flavorB=f; forceB=true; } else { flavorA=f; forceA=true; } }
    // Prime the incoming (silent) bank from the active bank: same smoothed
    // (raw) knob values and same filter state, so the fade hands over
    // between two settled renderings of the same signal, not a cold start.
    void primeIncoming(){
        if (activeIsB){ // incoming is A
            smoothed=smoothedB; for(int i=0;i<5;++i) biquads[(size_t)i].copyStateFrom(biquadsB[(size_t)i]); auxA.copyStateFrom(auxB); satDcA=satDcB; satPrevA=satPrevB; satEnvA=satEnvB;
        } else {        // incoming is B
            smoothedB=smoothed; for(int i=0;i<5;++i) biquadsB[(size_t)i].copyStateFrom(biquads[(size_t)i]); auxB.copyStateFrom(auxA); satDcB=satDcA; satPrevB=satPrevA; satEnvB=satEnvA;
        }
    }
    void updateCoeffsFor(std::array<Biquad,5>& bq, Biquad& aux, const std::array<BandParams,5>& sm, int flavor){
        if (flavor==0){ for(int i=0;i<5;++i) calcCoeffs(i,sampleRate,sm[(size_t)i].freq,sm[(size_t)i].gainDb,sm[(size_t)i].q,bq[(size_t)i]); aux.b0=1; aux.b1=0; aux.b2=0; aux.a1=0; aux.a2=0; }
        else { for(int i=0;i<5;++i){ float fO,gO,qO; double sO; flavorMap(flavor,i,sm[(size_t)i].freq,sm[(size_t)i].gainDb,sm[(size_t)i].q,fO,gO,qO,sO); calcCoeffsS(i,sampleRate,fO,gO,qO,sO,bq[(size_t)i]); } calcAuxCoeffs(flavor,sampleRate,sm[0],aux); }
    }
    float renderBank(bool isB, float input){
        auto& bq = isB? biquadsB : biquads;
        auto& sm = isB? smoothedB : smoothed;
        auto& aux = isB? auxB : auxA;
        int flavor = isB? flavorB : flavorA;
        bool& force = isB? forceB : forceA;
        float& satDc = isB? satDcB : satDcA;
        float& satPrev = isB? satPrevB : satPrevA;
        float& satEnv = isB? satEnvB : satEnvA;
        // smooth params toward targets (5ms-ish per sample coeff) -- the
        // shipped smoothing discipline, identical in every flavor.
        float c=0.002f; bool changed=false;
        for(int i=0;i<5;++i){ auto &s=sm[(size_t)i]; auto &t=params[(size_t)i]; s.on=t.on;
            float nf=s.freq+(t.freq-s.freq)*0.01f; float ng=s.gainDb+(t.gainDb-s.gainDb)*c; float nq=s.q+(t.q-s.q)*0.01f;
            if(std::abs(nf-s.freq)>1e-4||std::abs(ng-s.gainDb)>1e-5||std::abs(nq-s.q)>1e-4) changed=true; s.freq=nf;s.gainDb=ng;s.q=nq; }
        if(changed||force){ updateCoeffsFor(bq, aux, sm, flavor); force=false; }
        float out=input;
        for(int i=0;i<5;++i){ if(!sm[(size_t)i].on || std::abs(sm[(size_t)i].gainDb)<0.01f){ bq[(size_t)i].trackUnity(out); continue; } out=bq[(size_t)i].process(out); }
        if (flavor==1){
            // aux clearing dip (unity unless a low-shelf boost is dialled)
            if (aux.b0!=1.0 || aux.b1!=0.0 || aux.b2!=0.0) out=aux.process(out); else aux.trackUnity(out);
            out = applyShelfWarmth(sm, out, satDc, satPrev, satEnv);
        } else {
            aux.trackUnity(out);
        }
        return out;
    }
    // Vintage Shelf warmth: small boost-dependent even-harmonic component
    // from the SHELF bands only (Duke SS4: aim <=0.5% THD at +6 dB shelf
    // boost, 2nd-harmonic dominant). Drive is the sum of positive shelf
    // gains, so at all-zero (or cut-only) settings the shaper is bypassed
    // exactly and the flavor nulls against Clean.
    float applyShelfWarmth(const std::array<BandParams,5>& sm, float x, float& dc, float& prevIn, float& env){
        float pos = (sm[0].on? std::max(0.0f,sm[0].gainDb):0.0f) + (sm[4].on? std::max(0.0f,sm[4].gainDb):0.0f);
        float d = juce::jlimit(0.0f,1.0f, pos/12.0f);
        if (d<=0.001f) return x;
        // amplitude normalisation (same discipline as the compressor's
        // warmth): a peak-envelope follower, NOT the instantaneous |x| --
        // normalising per-sample would modulate the shaper at the signal
        // rate and manufacture odd harmonics. THD stays in its bar at any
        // signal level.
        env = std::max(std::abs(x), env*0.9995f);
        float ampScale = std::min(1.0f, 0.18f/std::max(0.05f, env));
        // Pure quadratic asymmetry (no tanh): a quadratic makes ONLY a
        // 2nd harmonic + DC, which is exactly the brief (2nd-dominant,
        // <=0.5%). A tanh term was tried first and benched at 0.88% THD
        // with the 3rd harmonic on top -- its odd-order term at working
        // amplitudes swamps the quadratic's 2nd. See build notes.
        auto shape=[&](float v){
            float asym=0.055f*d*ampScale;
            float u=v+asym*v*v;
            dc += 0.0013f*(u-dc); // ~10 Hz DC blocker (asymmetry DC)
            return u-dc;
        };
        float mid=shape(0.5f*(prevIn+x)); float end=shape(x); prevIn=x;
        return 0.5f*(mid+end);
    }
    void updateCoeffs(){ for(int i=0;i<5;++i) calcCoeffs(i,sampleRate,smoothed[(size_t)i].freq,smoothed[(size_t)i].gainDb,smoothed[(size_t)i].q,biquads[(size_t)i]); }
    double sampleRate=48000; bool eqOn=true; bool coeffsDirty=true;
    std::array<BandParams,5> params{ BandParams{true,100,0,1}, BandParams{true,300,0,1}, BandParams{true,1000,0,1}, BandParams{true,4000,0,1}, BandParams{true,10000,0,1} };
    std::array<BandParams,5> smoothed=params;
    std::array<Biquad,5> biquads{};
    // v1.2 parallel bank B + per-bank flavor/aux/warmth state
    std::array<BandParams,5> smoothedB=params;
    std::array<Biquad,5> biquadsB{};
    Biquad auxA{}, auxB{};
    int flavorA=0, flavorB=0, targetFlavor=0;
    bool activeIsB=false, fading=false; int fadePos=0;
    bool forceA=true, forceB=true;
    float satDcA=0, satPrevA=0, satDcB=0, satPrevB=0, satEnvA=0, satEnvB=0;
};
