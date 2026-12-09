#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <algorithm>
//==============================================================================
// Tube / vari-mu compressor (Duke spec §6 as amended by Addendum Part 2).
// - Progressive-ratio gain law, ~18 dB knee centred on Threshold (B2 table).
// - Program-dependent ballistics: transient-aware attack (up to 2.5x knob),
//   history-adaptive release (knob x (0.8+3.2*history), cap 1200 ms),
//   release slew <= 30 dB/s (B3).
// - Built-in tube warmth: asymmetric soft saturation driven SOLELY by the
//   smoothed GR amount; 0 at GR 0, ceiling at 12 dB GR / 4% THD (B4/B5).
//   No warmth knob. setWarmthEnabled() is an internal TEST toggle only.
// - §6.3 pause-gain freeze preserved. Manual makeup only.
// Activity meter (Addendum Part 1): display-only mirror of getGR() —
// fraction = GR/18, no engage point, no ballistics of its own.
class Compressor {
public:
    // Fix Round 2 Item 3 (T2'): dedicated silence-state constants (grep
    // targets for re-verification). These REPLACE the ReSpec Item 2
    // fast-fall constants/mechanism (kSilenceFallMs / kSilenceLineDb).
    static constexpr float kSilenceLineDb2  = -60.0f;  // same line as Re-Spec Item 2
    static constexpr float kSilenceConfirmMs = 5.0f;   // continuous below-line time to enter
    static constexpr float kSilenceFallMs2   = 2.0f;   // envSlow fall tau inside the silence state
    void prepare(double sr_){ sampleRate=sr_; reset(); }
    void reset(){ envFast=0; envSlow=0; grDb=0; history=0; transientFactor=0; spikeTime=0; dcBlock=0; prevWarm=0; belowLineTime=0; silenceCount=0; silenceState=false; lastTargetGR=0; }
    void setParameters(bool on_,float thrDb,float ratio_,float attackMs,float releaseMs,float makeupDb_){
        on=on_; threshold=thrDb; ratio=ratio_; attack=attackMs; release=releaseMs; makeupDb=makeupDb_;
    }
    void setWarmthEnabled(bool e){ warmthEnabled=e; } // test only (T4), not a user control
    float getGR() const { return grDb; }
    float getHistory() const { return history; }
    // Fix Round 2 Item 3 instrumentation (read-only, for the build notes)
    bool getSilenceState() const { return silenceState; }
    float getLastTargetGR() const { return lastTargetGR; }
    // Part 1 activity meter math (single source: the same GR value)
    static float activityMeterFraction(float gr){ return juce::jlimit(0.0f,1.0f, gr/18.0f); }
    static float activityMeterReadingDb(float gr){ return activityMeterFraction(gr)*18.0f; }
    static bool activityInRedZone(float gr){ return gr>10.0f; }

    // B2 vari-mu curve: steady-state GR for a detector level (dBFS).
    float gainReductionForLevel(float levelDb) const {
        float x = levelDb - threshold; // over-threshold in dB
        // Table for nominal 3:1 (slope 2/3), foot at -9 dB.
        static const float xs[8] = {-9.0f,-5.0f,0.0f,5.0f,10.0f,15.0f,20.0f,30.0f};
        // Fix Item 4 (T1 calibration): pre-compensated INTERNAL nodes -- the
        // contract remains the spec B2 table {0,0.5,2,4.5,7.5,11,15,22.5};
        // these constants divide out the measured ~0.89-0.93x detector
        // delivery ratio. Detector untouched.
        static const float ys[8] = {0.0f,0.5f,2.2f,5.4f,8.5f,12.1f,16.2f,24.3f};
        float sNom = 1.0f - 1.0f/std::max(1.0f,ratio);
        float scale = (sNom<=0.0f)?0.0f:(sNom/(2.0f/3.0f));
        if(x<=xs[0]||scale==0.0f) return 0.0f;
        float gr=0;
        if(x>=xs[7]){ float slopeEnd=(ys[7]-ys[6])/(xs[7]-xs[6])*scale; float capSlope=1.0f-1.0f/(2.0f*std::max(1.0f,ratio)); slopeEnd=std::min(slopeEnd,capSlope); gr=ys[7]*scale + (x-xs[7])*slopeEnd; return gr; }
        int i=0; while(i<6 && x>xs[i+1]) ++i;
        // Catmull-Rom tangents (per dB)
        auto tangent=[&](int k){ int a=std::max(0,k-1), b=std::min(7,k+1); return (ys[b]-ys[a])/(xs[b]-xs[a]); };
        float x0=xs[i], x1=xs[i+1], h=x1-x0, t=(x-x0)/h;
        float m0=tangent(i)*h, m1=tangent(i+1)*h;
        float t2=t*t, t3=t2*t;
        float h00=2*t3-3*t2+1, h10=t3-2*t2+t, h01=-2*t3+3*t2, h11=t3-t2;
        gr = h00*ys[i] + h10*m0 + h01*ys[i+1] + h11*m1;
        return std::max(0.0f, gr*scale);
    }

    float processSample(float input){
        if(!on){ envFast=0; envSlow=0; grDb=0; history=0; return input; }
        float a=std::abs(input);
        // Fix Round 2 Item 3 Part A: dedicated sample-level silence detector
        // on the RAW sample magnitude against the -60 dBFS line (0.001
        // linear), confirmed by 5 ms of continuous below-line samples. The
        // state exits on the first sample at/above the line. envFast /
        // envSlow are NOT repurposed for this.
        if (a < 0.001f) ++silenceCount; else silenceCount = 0;   // |input| < -60 dBFS
        silenceState = (float) silenceCount >= kSilenceConfirmMs * 0.001f * (float) sampleRate;
        // dual detector branches (B3): fast ~1 ms, slow ~30 ms peak followers
        auto follow=[&](float env,float target,float tauMs){ float c=1.0f-std::exp(-1.0f/((tauMs*0.001f)*(float)sampleRate)); return env+c*(target-env); };
        envFast = (a>envFast)? follow(envFast,a,1.0f) : follow(envFast,a,30.0f);
        float fastDb=20.0f*std::log10(std::max(envFast,1.0e-7f));
        // Fix Round 2 Item 3 Part B: inside the silence state, envSlow's
        // fall tau is kSilenceFallMs2 (2 ms) instead of the shipped 150 ms.
        // This supersedes the ReSpec Item 2 fast-fall. Outside the silence
        // state envSlow's fall is the shipped 150 ms in full.
        float slowFallMs = silenceState ? kSilenceFallMs2 : 150.0f;
        envSlow = (a>envSlow)? follow(envSlow,a,20.0f) : follow(envSlow,a,slowFallMs); // peak-ish programme level: slow release so the level reads the programme peak, not the rectified average
        float slowDb=20.0f*std::log10(std::max(envSlow,1.0e-7f));
        float levelDb=slowDb; // programme level drives the gain law
        // transient detection: fast exceeds slow by >6 dB, brief (<30 ms)
        bool spike = (fastDb-slowDb)>6.0f;
        if(spike) spikeTime += 1.0/sampleRate; else spikeTime=0;
        float spikeTarget = (spike && spikeTime<0.030)?1.0f:0.0f;
        transientFactor += 0.002f*(spikeTarget-transientFactor); // smooth, no steps
        float effAttack = attack*(1.0f+1.5f*transientFactor); // knob x1.0 .. x2.5
        // history integrator (B3): builds ~1.5 s of GR>2, forgets ~3 s quiet.
        // Fix Round 2 Item 3 Part D: while the silence state holds, the
        // integrator is HELD (neither builds nor decays), so the value the
        // silence-state release law reads is the one earned before the
        // pause; on exit the shipped law resumes. The law itself is
        // untouched.
        float dt=(float)(1.0/sampleRate);
        if (! silenceState)
        {
            if(grDb>2.0f) history=std::min(1.0f, history+dt/1.5f); else history=std::max(0.0f, history-dt/3.0f);
        }
        float effRelease = std::min(1200.0f, release*(0.8f+3.2f*history));
        float targetGR = gainReductionForLevel(levelDb);
        lastTargetGR = targetGR; // instrumentation only
        // Fix Item 3 (T2/C3 reconciliation, supersedes old §6.3 freeze):
        // track continuous time below the freeze line (Threshold - 12 dB).
        bool freeze = levelDb < (threshold-12.0f); // freeze LINE unchanged
        if(freeze) belowLineTime += dt; else belowLineTime = 0.0f;
        if(freeze && targetGR < grDb && grDb <= 0.5f && belowLineTime < 1.0f){
            // Phase 2 (freeze): GR already <= 0.5 dB -- hold it exactly.
        } else if(freeze && targetGR < grDb && grDb <= 0.5f){
            // Phase 3 (leak): after 1.0 s continuous silence, leak the held
            // residual to 0 at <= 2 dB/s (dedicated slew; release branch off).
            grDb = std::max(0.0f, grDb - 2.0f*dt);
        } else if(targetGR > grDb){
            float c=1.0f-std::exp(-1.0f/((effAttack*0.001f)*(float)sampleRate));
            grDb += c*(targetGR-grDb);
        } else {
            // Fix Round 2 Item 3 Part C: silence-state release law. The
            // freeze phases above take precedence and are unchanged; this
            // law applies only in this release branch, while silenceState
            // holds AND grDb > 0.5 dB, in place of the B3 effRelease (B3 is
            // suspended in silence, not edited). The frozen 30 dB/s slew
            // cap stays inside the max() in every branch, including here.
            float effR = effRelease;
            if (silenceState && grDb > 0.5f)
                effR = release * (0.25f + 1.25f * history);   // ms
            float c=1.0f-std::exp(-1.0f/((effR*0.001f)*(float)sampleRate));
            float expNext = grDb + c*(targetGR-grDb);
            float slewNext = grDb - 30.0f*dt; // <=30 dB/s release slew (B3)
            grDb = std::max({expNext, slewNext, targetGR});
            if(grDb<0) grDb=0;
        }
        float gained = input*std::pow(10.0f,(-grDb)/20.0f);
        float warmed = warmthEnabled? applyWarmth(gained, grDb) : gained;
        return warmed*std::pow(10.0f,makeupDb/20.0f);
    }
    void processBlock(float* d,int n){ for(int i=0;i<n;++i) d[i]=processSample(d[i]); }
private:
    float applyWarmth(float x, float gr){
        if(gr<0.05f) return x; // GR 0 = bit-clean contribution (B4)
        float d=std::min(gr,12.0f)/12.0f; // drive saturates at 12 dB GR
        warmEnv = std::max(std::abs(x), warmEnv*0.9995f);
        float ampScale = std::min(1.0f, 0.18f/std::max(0.05f,warmEnv)); // THD is amplitude-sensitive: normalise so the 4% ceiling holds at any post-GR level
        // 2x oversampled asymmetric soft shaper (midpoint linear interp)
        auto shape=[&](float v){
            float k=1.0f+0.6f*d*ampScale; float asym=0.35f*d*ampScale;
            float u=v+asym*v*v;
            float y=std::tanh(k*u)/k;
            dcBlock += 0.0013f*(y-dcBlock); // ~10 Hz DC blocker (asymmetry DC)
            return y-dcBlock;
        };
        float mid=shape(0.5f*(prevWarmIn+x)); float end=shape(x); prevWarmIn=x;
        float y=0.5f*(mid+end); // decimate pair average (approx)
        (void)prevWarm;
        // loudness compensation: tanh/k is unity at small signal; correct
        // the mild peak softening so RMS stays within +-0.5 dB (B4).
        float comp=1.0f+0.05f*d;
        return y*comp;
    }
    double sampleRate=48000; bool on=false; float threshold=-18, ratio=3, attack=10, release=100, makeupDb=0;
    bool warmthEnabled=true;
    float envFast=0, envSlow=0, grDb=0, history=0, transientFactor=0, spikeTime=0, dcBlock=0, prevWarm=0, prevWarmIn=0, warmEnv=0;
    float belowLineTime=0; // Fix Item 3: continuous seconds below the freeze line
    int silenceCount=0; bool silenceState=false; // Fix Round 2 Item 3 Part A
    float lastTargetGR=0; // Fix Round 2 Item 3 instrumentation only
};
