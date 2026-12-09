#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <array>
#include <algorithm>
//==============================================================================
// Brick-wall true-peak safety limiter (Limiter Addendum §L2).
// Stereo-linked, 1.0 ms lookahead, 4x-oversampled DETECTOR only (windowed-sinc
// interpolation of the detector path; main audio path stays at base rate).
// Internal target = Ceiling - 0.2 dB. Two controls only: on/off, Ceiling.
// Off = fully out of circuit (no delay, sample-exact). Dual-slope auto-release
// 50 ms -> 300 ms by limiting-activity history, hard bounds 40..400 ms,
// release slew <= 30 dB/s.
class StereoLimiter {
public:
    void prepare(double sr_){ sampleRate=sr_; lookahead=(int)std::round(0.001*sr_); reset(); buildSinc(); }
    void reset(){ delayL.fill(0); delayR.fill(0); peakDelay.fill(0); histL.fill(0); histR.fill(0); writePos=0; histPos=0; gain=1.0f; activity=0; ceilingSmooth=ceilingDb; ceilingInit=false; pendingTpL=0; pendingTpR=0; }
    void setParameters(bool on_, float ceilingDb_){ on=on_; ceilingDb=ceilingDb_; if(!ceilingInit){ ceilingSmooth=ceilingDb_; ceilingInit=true; } }
    bool isOn() const { return on; }
    int getLatencySamples() const { return on? lookahead:0; }
    float getGR() const { return -20.0f*std::log10(std::max(gain,1.0e-6f)); }
    float getCeiling() const { return ceilingSmooth; }
    // 4x sinc-interpolated true-peak estimate centred on sample index -1 of history
    float truePeakAtCentre(const std::array<float,32>& h, int centrePos) const {
        float peak=0;
        for(int ph=0; ph<4; ++ph){
            float v=0;
            for(int tap=0; tap<16; ++tap){
                int idx=(centrePos-7+tap)%32; if(idx<0) idx+=32;
                v += h[(size_t)idx]*sincCoef[ph][tap];
            }
            peak=std::max(peak, std::abs(v));
        }
        return peak;
    }
    void processPair(float& l, float& r){
        if(!on){ return; }
        // ceiling smoothing >=5 ms
        float cc=1.0f-std::exp(-1.0f/(0.005f*(float)sampleRate)); ceilingSmooth += cc*(ceilingDb-ceilingSmooth);
        float targetLin=std::pow(10.0f,(ceilingSmooth-0.2f)/20.0f);
        // push input into delay + history
        delayL[(size_t)writePos]=l; delayR[(size_t)writePos]=r;
        histL[(size_t)histPos]=l; histR[(size_t)histPos]=r;
        // true peak for the sample 1 back (needs one future sample for the interpolator centre)
        int centre=(histPos-1)%32; if(centre<0) centre+=32;
        float tp=std::max(truePeakAtCentre(histL,centre), truePeakAtCentre(histR,centre));
        peakDelay[(size_t)writePos]=tp; // aligned approx with the sample entering now (1-sample detector lag absorbed in lookahead)
        // exit sample
        int readPos=(writePos-lookahead)%(int)delayL.size(); if(readPos<0) readPos+=(int)delayL.size();
        float outL=delayL[(size_t)readPos], outR=delayR[(size_t)readPos];
        // needed gain: min over peaks from exit sample through the lookahead window
        float needed=1.0f;
        for(int k=0;k<=lookahead;++k){ int idx=(readPos+k)%(int)peakDelay.size(); float pk=peakDelay[(size_t)idx]; if(pk>targetLin) needed=std::min(needed, targetLin/std::max(pk,1.0e-9f)); }
        // activity history for release law
        float grNow=-20.0f*std::log10(std::max(gain,1.0e-6f)); float dt=1.0f/(float)sampleRate;
        if(grNow>0.5f) activity=std::min(1.0f, activity+dt/0.5f); else activity=std::max(0.0f, activity-dt/2.0f);
        float relTauMs=juce::jlimit(40.0f,400.0f, 50.0f+activity*250.0f);
        if(needed < gain){
            float c=1.0f-std::exp(-1.0f/((0.00025f)*(float)sampleRate)); // ~0.25 ms attack smoothing; over the 48-sample lookahead the gain is ~98% in place before the peak exits
            gain += c*(needed-gain);
        } else {
            float c=1.0f-std::exp(-1.0f/((relTauMs*0.001f)*(float)sampleRate));
            float expNext=gain + c*(needed-gain);
            // slew limit on release in dB: gain may rise at most 30 dB/s
            float maxGainDb=-20.0f*std::log10(std::max(gain,1.0e-6f)) - 30.0f*dt; // GR decreases by <=30*dt
            float slewGain=std::pow(10.0f, -std::max(0.0f,maxGainDb)/20.0f); if(maxGainDb<0) slewGain=1.0f;
            float slewNext=std::min(needed, slewGain);
            gain=std::min(expNext, slewNext); gain=std::min(gain, needed); if(needed>=1.0f) gain=std::min(gain,1.0f);
        }
        if(gain>1.0f) gain=1.0f;
        l=outL*gain; r=outR*gain;
        // exit backstop: the exiting sample itself never crosses the internal target
        { float pk=std::max(std::abs(l),std::abs(r)); if(pk>targetLin){ float s=targetLin/pk; l*=s; r*=s; } }
        writePos=(writePos+1)%(int)delayL.size(); histPos=(histPos+1)%32;
    }
private:
    void buildSinc(){
        // windowed-sinc interpolation kernels: output sample at centre + ph/4, taps over centre-7..centre+8
        for(int ph=0; ph<4; ++ph){ double frac=ph/4.0; double sum=0;
            for(int tap=0; tap<16; ++tap){ double x=(tap-7)-frac; double s=(std::abs(x)<1e-9)?1.0:std::sin(juce::MathConstants<double>::pi*x)/(juce::MathConstants<double>::pi*x); double w=0.5+0.5*std::cos(juce::MathConstants<double>::pi*x/8.0); sincCoef[ph][tap]=(float)(s*w); sum+=s*w; }
            for(int tap=0; tap<16; ++tap) sincCoef[ph][tap]/=(float)sum;
        }
    }
    double sampleRate=48000; bool on=true; float ceilingDb=-1.0f, ceilingSmooth=-1.0f;
    int lookahead=48; std::array<float,4096> delayL{}, delayR{}; std::array<float,4096> peakDelay{};
    std::array<float,32> histL{}, histR{}; int writePos=0, histPos=0; float gain=1.0f, activity=0, pendingTpL=0, pendingTpR=0; bool ceilingInit=false;
    float sincCoef[4][16]{};
};
