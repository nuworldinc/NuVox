#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <algorithm>
#include <array>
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
    void reset(){ envFast=0; envSlow=0; grDb=0; history=0; transientFactor=0; spikeTime=0; dcBlock=0; prevWarm=0; belowLineTime=0; silenceCount=0; silenceState=false; lastTargetGR=0; for(auto &s:fstate) s.reset(); }
    void setParameters(bool on_,float thrDb,float ratio_,float attackMs,float releaseMs,float makeupDb_){
        on=on_; threshold=thrDb; ratio=ratio_; attack=attackMs; release=releaseMs; makeupDb=makeupDb_;
    }
    void setWarmthEnabled(bool e){ warmthEnabled=e; } // test only (T4), not a user control
    //==========================================================================
    // v1.2 FLAVOR SELECTOR (Victor, per Duke's flavor spec SS3 + feasibility
    // SS2.1/SS2.3). flavorComp is an APVTS AudioParameterChoice, APPEND-ONLY:
    // indexes are stored by hosts as numbers and may never be reordered or
    // removed.   0 = Studio Tube (DEFAULT -- the shipped vari-mu path below,
    // untouched), 1 = Optical Smooth, 2 = Fast Punch, 3 = Gentle Level.
    // Inactive flavors run CHEAP SHADOW STATE only (their own GR ballistics
    // + history, fed by the real detector level) so a switch lands on a
    // settled model -- the optical two-stage release in particular is a
    // level-history behaviour and must never wake up cold. No allocation,
    // no locks on the audio thread; all state is inline.
    void setFlavor(int f){ flavor = juce::jlimit(0,3,f); }
    int getFlavor() const { return flavor; }
    float getFlavorGR(int f) const { return (f>=1&&f<=3)? fstate[(size_t)f].grDb : grDb; }
    float getGR() const { return flavor==0? grDb : fstate[(size_t)flavor].grDb; }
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
        if(!on){ envFast=0; envSlow=0; grDb=0; history=0; for(auto &s:fstate) s.reset(); return input; }
        float levelDb = detectorLevel(input);
        // v1.2: shadow-step every INACTIVE model on the real detector
        // level (cheap state only -- no audio rendered). Flavor 0's own
        // path below is the shipped code, expression for expression.
        // The Studio Tube ballistics shadow-step too while a flavor is
        // active: without that, switching BACK to Tube landed on a cold
        // GR/history state and the post-fade render sat up to 44 LSB16
        // away from the destination render at extreme settings (measured,
        // see build notes). Its warmth-shaper state cannot shadow (it
        // needs the audio), but it re-settles inside the 20 ms fade,
        // where the tube side renders for real.
        if (flavor != 0) (void) tubeStepGR (levelDb);
        for (int f=1; f<=3; ++f) if (f != flavor) (void) flavorStepGR (f, fstate[(size_t)f], levelDb);
        return renderFromGR (flavor, input, stepGR (flavor, levelDb));
    }
    // v1.2: flavor crossfade step (called by the processor for the 20 ms
    // of a comp flavor switch only). GAIN-DOMAIN morph, not an audio
    // crossfade: both sides step their own GR ballistics on the shared
    // detector, the GR trajectory (dB) is interpolated, and ONE gained
    // signal is rendered; only the small warmth component is crossfaded
    // between the two shapers. Why: an audio-domain crossfade's worst
    // sample-step in the fade window ran ~1.2% ABOVE the destination
    // render's own worst step at the loudest sample under extreme
    // settings (the (new-old)*dw/dt term); the gain-domain morph's step
    // structure is the destination's own, by construction (measured --
    // see build notes). At w<=0 / >=1 the result is the pure side.
    float processSampleFade(float input, int fOld, int fNew, float wNew){
        if(!on){ envFast=0; envSlow=0; grDb=0; history=0; for(auto &s:fstate) s.reset(); return input; }
        float levelDb = detectorLevel(input);
        if (fOld != 0 && fNew != 0) (void) tubeStepGR (levelDb); // tube shadows while both fade sides are flavors
        for (int f=1; f<=3; ++f) if (f != fOld && f != fNew) (void) flavorStepGR (f, fstate[(size_t)f], levelDb);
        float grOld = stepGR (fOld, levelDb);
        float grNew = stepGR (fNew, levelDb);
        if (wNew <= 0.0f) return renderFromGR (fOld, input, grOld);
        if (wNew >= 1.0f) return renderFromGR (fNew, input, grNew);
        float grMix = grOld + (grNew - grOld) * wNew;
        float gained = input*std::pow(10.0f,(-grMix)/20.0f);
        float warmOld = warmthEnabled? warmthOf (fOld, gained, grOld) : gained;
        float warmNew = warmthEnabled? warmthOf (fNew, gained, grNew) : gained;
        float warmed = warmOld*(1.0f-wNew)+warmNew*wNew;
        return warmed*std::pow(10.0f,makeupDb/20.0f);
    }
    void processBlock(float* d,int n){ for(int i=0;i<n;++i) d[i]=processSample(d[i]); }
private:
    //==========================================================================
    // v1.2 flavor machinery. FlavorState is the per-flavor carried state:
    // GR ballistics + history for all three, the optical level-memory and
    // release bookkeeping for flavor 1, and a private warmth-shaper state
    // per flavor (the tube path keeps its own members, untouched).
    struct FlavorState {
        float grDb=0, history=0, belowTime=0;
        float optoMem=0, relStart=0; bool releasing=false;
        float dcBlock=0, prevIn=0, warmEnv=0;
        void reset(){ *this = FlavorState(); }
    };
    std::array<FlavorState,4> fstate{};
    int flavor=0;

    // Steady-state GR laws (Duke SS3). Soft-knee helper: g(x) is 0 below
    // -k/2, x above +k/2, quadratic between; GR = slope * g(x).
    float flavorTargetGR(int f, float levelDb) const {
        float x = levelDb - threshold; // over-threshold in dB
        auto knee=[&](float v,float k){ if(v<=-k*0.5f) return 0.0f; if(v>=k*0.5f) return v; float u=v+k*0.5f; return u*u/(2.0f*k); };
        if (f==1){ // Optical Smooth: ~3-4:1 law (ratio knob scales it gently, 2:1..5:1), wide 12 dB knee
            float rEff=juce::jlimit(2.0f,5.0f, ratio*(3.5f/3.0f));
            return (1.0f-1.0f/rEff)*knee(x,12.0f);
        }
        if (f==2){ // Fast Punch: ratio tracks the knob literally, hard narrow 4 dB knee
            float rEff=std::max(1.0f,ratio);
            return (1.0f-1.0f/rEff)*knee(x,4.0f);
        }
        // Gentle Level: effective ratio capped ~1.6:1 regardless of knob, wide 18 dB knee
        float rEff=std::min(std::max(1.0f,ratio),1.6f);
        return (1.0f-1.0f/rEff)*knee(x,18.0f);
    }

    // One ballistics step for flavor f against state s; returns the new GR.
    // Used BOTH for the active flavor's render and for shadow tracking of
    // the inactive flavors (same law, same history -- that is the point).
    float flavorStepGR(int f, FlavorState& s, float levelDb){
        float dt=(float)(1.0/sampleRate);
        // history integrator: same discipline as the tube path (B3) --
        // builds ~1.5 s of GR>2, forgets ~3 s quiet.
        if (s.grDb>2.0f) s.history=std::min(1.0f, s.history+dt/1.5f); else s.history=std::max(0.0f, s.history-dt/3.0f);
        float target = flavorTargetGR(f, levelDb);
        // Pause freeze phases, same lines as the tube path: hold a <=0.5 dB
        // residual exactly for 1 s below the freeze line, then leak to 0 at
        // <=2 dB/s. (The silence-state B3 suspension is a tube-path fix and
        // is not replicated in the flavor laws.)
        bool freeze = levelDb < (threshold-12.0f);
        if(freeze) s.belowTime += dt; else s.belowTime = 0.0f;
        if(freeze && target < s.grDb && s.grDb <= 0.5f && s.belowTime < 1.0f){
            // hold exactly
        } else if(freeze && target < s.grDb && s.grDb <= 0.5f){
            s.grDb = std::max(0.0f, s.grDb - 2.0f*dt);
        } else if(target > s.grDb){
            // Attack laws (knobs stay live as offsets around each law):
            //  Optical: centred ~10 ms, geometric blend with the knob.
            //  Fast Punch: knob x 0.05 -- extends BELOW the 0.1 ms floor
            //    for this flavor only (Duke SS3, flagged build cost 1).
            //  Gentle: slow by design, 30 ms + 2x knob, transients pass.
            float atkMs = (f==1)? std::sqrt(10.0f*std::max(0.1f,attack))
                        : (f==2)? attack*0.05f
                        : 30.0f+2.0f*attack;
            float c=1.0f-std::exp(-1.0f/((atkMs*0.001f)*(float)sampleRate));
            s.grDb += c*(target-s.grDb);
            s.releasing=false;
        } else {
            float tauMs; float slewCap = 30.0f; // dB/s, the house B3 cap
            if (f==1) slewCap = 400.0f; // optical: the B3 cap would bind stage 1 itself (87 ms tau at deep GR falls faster than 30 dB/s); 400 is a runaway guard only, the two-stage law shapes the release
            if (f==1){
                // Optical two-stage release: stage 1 falls to 50% of the
                // release-start GR with tau 87 ms (50% reached at ~60 ms);
                // stage 2 is the program tail, 0.5-5 s, lengthened by the
                // T4-style level memory (optoMem). Release knob scales both.
                if (!s.releasing){ s.releasing=true; s.relStart=s.grDb; }
                float halfPt = std::max(target, 0.5f*s.relStart);
                if (s.grDb > halfPt) tauMs = 87.0f*(release/100.0f);
                else { float norm=juce::jlimit(0.0f,1.0f, s.optoMem/8.0f); tauMs = (0.5f+4.5f*norm)*(release/100.0f)*1000.0f; }
            } else if (f==2){
                tauMs = release*0.5f; slewCap=120.0f; // single-stage, faster; cap raised for this flavor only (a 30 dB/s cap would make the "faster" law slower than the knob -- see build notes)
            } else {
                tauMs = std::min(2000.0f, release*(2.0f+3.0f*s.history)); // long program release
            }
            float c=1.0f-std::exp(-1.0f/((tauMs*0.001f)*(float)sampleRate));
            float expNext = s.grDb + c*(target-s.grDb);
            float slewNext = s.grDb - slewCap*dt;
            s.grDb = std::max({expNext, slewNext, target});
            if(s.grDb<0) s.grDb=0;
        }
        if (f==1){ // level memory: builds ~1.5 s while GR runs, forgets ~4 s
            float tau = (s.grDb > s.optoMem)? 1.5f : 4.0f;
            s.optoMem += (s.grDb - s.optoMem)*(dt/tau);
        }
        return s.grDb;
    }

    //==========================================================================
    // Shared detector (extracted verbatim from the shipped processSample in
    // the v1.2 refactor so the dual-render fade path runs the SAME detector
    // once per sample; every expression is unchanged and in the same order,
    // which is what keeps the all-default render bit-identical). fastDb /
    // slowDb are parked in members for the tube ballistics' transient step.
    float lastFastDb=-120.0f, lastSlowDb=-120.0f;
    float detectorLevel(float input){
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
        lastFastDb=fastDb; lastSlowDb=slowDb;
        return slowDb; // programme level drives the gain law
    }

    // The shipped Studio Tube ballistics (extracted verbatim, same reason
    // as detectorLevel): steps grDb/history/transient state and returns
    // the new grDb.
    float tubeStepGR(float levelDb){
        float fastDb=lastFastDb, slowDb=lastSlowDb;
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
        return grDb;
    }

    // Step one model's GR ballistics for this sample and return its GR.
    // Flavor 0 is the shipped tube ballistics; 1-3 are the flavor laws.
    float stepGR(int f, float levelDb){
        return f==0? tubeStepGR(levelDb) : flavorStepGR (f, fstate[(size_t)f], levelDb);
    }
    // One model's warmth shaper applied to an already-gained sample.
    float warmthOf(int f, float gained, float gr){
        return f==0? applyWarmth(gained, gr) : applyWarmthFlavor(gained, gr, fstate[(size_t)f], f);
    }
    // Render one model for this sample from a stepped GR: gain, warmth,
    // makeup. Flavor 0 is the shipped render, expression for expression.
    float renderFromGR(int f, float input, float gr){
        float gained = input*std::pow(10.0f,(-gr)/20.0f);
        float warmed = warmthEnabled? warmthOf (f, gained, gr) : gained;
        return warmed*std::pow(10.0f,makeupDb/20.0f);
    }

    // GR-linked warmth for flavors 1-3: the tube shaper's algorithm with
    // per-flavor drive/asymmetry (same amplitude normalisation, so the
    // standing 4% THD ceiling discipline holds at any post-GR level).
    //  Optical: 2nd-harmonic dominant, soft.  Fast Punch: harder drive,
    //  much less asymmetry -> relatively more 3rd harmonic.  Gentle:
    //  bottom of the THD bars.
    float applyWarmthFlavor(float x, float gr, FlavorState& s, int f){
        if(gr<0.05f) return x; // GR 0 = bit-clean contribution, as B4
        float d=std::min(gr,12.0f)/12.0f;
        s.warmEnv = std::max(std::abs(x), s.warmEnv*0.9995f);
        float ampScale = std::min(1.0f, 0.18f/std::max(0.05f,s.warmEnv));
        float kAmt   = (f==1)? 0.45f : (f==2)? 0.85f : 0.05f;
        float asymAmt= (f==1)? 0.42f : (f==2)? 0.10f : 0.14f;
        float compAmt= (f==1)? 0.04f : (f==2)? 0.06f : 0.02f;
        auto shape=[&](float v){
            float k=1.0f+kAmt*d*ampScale; float asym=asymAmt*d*ampScale;
            float u=v+asym*v*v;
            float y=std::tanh(k*u)/k;
            s.dcBlock += 0.0013f*(y-s.dcBlock);
            return y-s.dcBlock;
        };
        float mid=shape(0.5f*(s.prevIn+x)); float end=shape(x); s.prevIn=x;
        float y=0.5f*(mid+end);
        float comp=1.0f+compAmt*d;
        return y*comp;
    }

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
