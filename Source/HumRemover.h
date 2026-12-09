#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <algorithm>
// Time-domain IIR notch comb for mains hum (Duke spec §3).
// Modes: 0=Off, 1=Auto, 2=60Hz, 3=50Hz
class HumRemover {
public:
    static constexpr int maxHarmonics = 20;
    struct Notch {
        float b0=1,b1=0,b2=0,a1=0,a2=0,x1=0,x2=0,y1=0,y2=0;
        bool engaged=false; float freq=0;
        void set(float f,double sr){
            freq=f; double q = std::max(2.0, (f<=70? (f/4.0) : 15.0)); // Q~15 constant (BW proportional, capped growth)
            // constant Q = fundamental/4 : for 60Hz Q=15, 50Hz Q=12.5
            q = (f<=70? f/4.0 : (f/ (f/15.0))); q=15.0; if(f<55) q=12.5;
            double w0=2.0*juce::MathConstants<double>::pi*f/sr;
            double alpha=std::sin(w0)/(2.0*q); double cs=std::cos(w0);
            double a0=1.0+alpha; b0=(float)(1.0/a0); b1=(float)(-2.0*cs/a0); b2=(float)(1.0/a0);
            a1=(float)(-2.0*cs/a0); a2=(float)((1.0-alpha)/a0);
        }
        float process(float x){ float y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2; x2=x1;x1=x;y2=y1;y1=y; return y; }
        void track(float x){ x2=x1;x1=x;y2=y1;y1=x; } // keep state warm when disengaged (unity)
    };
    void prepare(double sr_){ sampleRate=sr_; reset(); }
    void reset(){ for(auto &n:notches){n.x1=n.x2=n.y1=n.y2=0;n.engaged=false;} detectBuf.fill(0); bufPos=0; bufCount=0; sinceDetect=0; detectedFund=0; audibleTime=0; }
    void setMode(int m){ if(m!=mode){mode=m; detectedFund=0; sinceDetect=0; rebuild();} }
    int getMode() const { return mode; }
    int getDetectedFundamental() const { return detectedFund; }
    float processSample(float input){
        if(mode==0) return input;
        // collect for auto detection
        if(mode==1){
            detectBuf[(size_t)bufPos]=input; bufPos=(bufPos+1)%(int)detectBuf.size(); if(bufCount<(int)detectBuf.size()) ++bufCount;
            if(++sinceDetect>=2400){ sinceDetect=0; runDetection(); }
            if(detectedFund==0) return input;
        }
        float out=input;
        for(auto &n: notches){ if(n.freq<=0) continue; if(n.engaged) out=n.process(out); else n.track(out); }
        return out;
    }
    void processBlock(float* d,int n){ for(int i=0;i<n;++i) d[i]=processSample(d[i]); }
private:
    void rebuild(){
        for(auto &n: notches){ n.freq=0; n.engaged=false; }
        int fund = (mode==2?60:(mode==3?50:(mode==1?detectedFund:0)));
        if(fund==0) return;
        int count = (fund==60?16:20);
        for(int i=0;i<count;++i){ float f=(float)fund*(float)(i+1); if(f>1000.0f) break; notches[(size_t)i].set(f,sampleRate); notches[(size_t)i].engaged = (mode!=1) ? true : autoEngaged[(size_t)i]; if(mode!=1) notches[(size_t)i].engaged=true; }
    }
    double goertzel(double freq) const {
        int N=bufCount; if(N<480) return 0;
        double w=2.0*juce::MathConstants<double>::pi*freq/sampleRate; double cw=std::cos(w); double coeff=2.0*cw;
        double s0=0,s1=0,s2=0;
        // iterate in chronological order
        for(int i=0;i<N;++i){ int idx=(bufPos-N+i); idx%= (int)detectBuf.size(); if(idx<0) idx+=(int)detectBuf.size(); double x=detectBuf[(size_t)idx]; s0=x+coeff*s1-s2; s2=s1;s1=s0; }
        double power=s1*s1+s2*s2-coeff*s1*s2; return std::sqrt(std::max(0.0,power))/ (double)N *2.0; // approx amplitude
    }
    void runDetection(){
        if(bufCount<2400) return;
        double rms=0; for(int i=0;i<bufCount;++i) rms+=(double)detectBuf[(size_t)i]*detectBuf[(size_t)i]; rms=std::sqrt(rms/bufCount);
        if(rms<1.0e-6) return;
        double a50=goertzel(50.0), a60=goertzel(60.0);
        double db50=20*std::log10(std::max(a50,1e-12)), db60=20*std::log10(std::max(a60,1e-12));
        int chosen=0;
        if(db50<-60 && db60<-60) chosen=0;
        else if(db60>=db50) chosen=60; else chosen=50;
        // per spec pick stronger anyway if >=-60
        if(chosen!=detectedFund){ detectedFund=chosen;
            // per-harmonic engagement for auto
            autoEngaged.fill(false);
            if(chosen>0){ int count=(chosen==60?16:20); for(int i=0;i<count;++i){ double a=goertzel((double)chosen*(i+1)); double db=20*std::log10(std::max(a,1e-12)); autoEngaged[(size_t)i]=(db>-70.0); } }
            rebuild();
        } else if(chosen>0){
            // refresh engagement occasionally
            int count=(chosen==60?16:20); for(int i=0;i<count;++i){ double a=goertzel((double)chosen*(i+1)); double db=20*std::log10(std::max(a,1e-12)); autoEngaged[(size_t)i]=(db>-70.0); }
            // apply engagement without resetting state: update flags only
            for(int i=0;i<count;++i) notches[(size_t)i].engaged=autoEngaged[(size_t)i];
        }
    }
    double sampleRate=48000; int mode=1;
    std::array<Notch,maxHarmonics> notches{};
    std::array<bool,maxHarmonics> autoEngaged{};
    std::array<float,4800> detectBuf{}; int bufPos=0,bufCount=0,sinceDetect=0; int detectedFund=0; double audibleTime=0;
};
