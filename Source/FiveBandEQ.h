#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include <array>
#include <algorithm>
// 5-band parametric EQ (Duke spec §7): RBJ biquads, smoothed params.
struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0; double x1=0,x2=0,y1=0,y2=0;
    float process(float x){ double y=b0*x+b1*x1+b2*x2-a1*y1-a2*y2; x2=x1;x1=x;y2=y1;y1=y; return (float)y; }
    void trackUnity(float x){ x2=x1;x1=x;y2=y1;y1=x; }
    void reset(){ x1=x2=y1=y2=0; }
};
class FiveBandEQ {
public:
    struct BandParams { bool on=true; float freq=1000; float gainDb=0; float q=1.0f; };
    void prepare(double sr_){ sampleRate=sr_; reset(); }
    void reset(){ for(auto &b:biquads) b.reset(); smoothed=params; coeffsDirty=true; updateCoeffs(); }
    void setOn(bool o){ eqOn=o; }
    bool getOn() const { return eqOn; }
    void setBand(int idx, bool on,float freq,float gainDb,float q){ if(idx<0||idx>4) return; params[(size_t)idx]={on,freq,gainDb,q}; }
    BandParams getBand(int i) const { return params[(size_t)i]; }
    static void calcCoeffs(int bandIdx, double sr, float freq,float gainDb,float q, Biquad& out){
        double A=std::pow(10.0,gainDb/40.0); double w0=2.0*juce::MathConstants<double>::pi*juce::jlimit(20.0,sr*0.45,(double)freq)/sr;
        double cw=std::cos(w0), sw=std::sin(w0);
        constexpr double shelfS = 1.3; // Fix Item 5 (E3): shelf slope, both shelves, one constant (was 0.7)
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
    double magnitudeDb(double freq) const {
        double total=0; // use current target params
        for(int i=0;i<5;++i){ if(!params[(size_t)i].on) continue; if(std::abs(params[(size_t)i].gainDb)<0.001f) continue; Biquad b; calcCoeffs(i,sampleRate,params[(size_t)i].freq,params[(size_t)i].gainDb,params[(size_t)i].q,b);
            double w=2.0*juce::MathConstants<double>::pi*freq/sampleRate; std::complex<double> z1=std::polar(1.0,-w), z2=std::polar(1.0,-2*w);
            std::complex<double> H=(b.b0+b.b1*z1+b.b2*z2)/(1.0+b.a1*z1+b.a2*z2); total+=20*std::log10(std::max(1e-9,std::abs(H))); }
        return total;
    }
    float processSample(float input){
        if(!eqOn){ for(auto &b:biquads) b.trackUnity(input); return input; }
        // smooth params toward targets (5ms-ish per sample coeff)
        float c=0.002f; bool changed=false;
        for(int i=0;i<5;++i){ auto &s=smoothed[(size_t)i]; auto &t=params[(size_t)i]; s.on=t.on;
            float nf=s.freq+(t.freq-s.freq)*0.01f; float ng=s.gainDb+(t.gainDb-s.gainDb)*c; float nq=s.q+(t.q-s.q)*0.01f;
            if(std::abs(nf-s.freq)>1e-4||std::abs(ng-s.gainDb)>1e-5||std::abs(nq-s.q)>1e-4) changed=true; s.freq=nf;s.gainDb=ng;s.q=nq; }
        if(changed) updateCoeffs();
        float out=input;
        for(int i=0;i<5;++i){ if(!smoothed[(size_t)i].on || std::abs(smoothed[(size_t)i].gainDb)<0.01f){ biquads[(size_t)i].trackUnity(out); continue; } out=biquads[(size_t)i].process(out); }
        return out;
    }
    void processBlock(float* d,int n){ for(int i=0;i<n;++i) d[i]=processSample(d[i]); }
private:
    void updateCoeffs(){ for(int i=0;i<5;++i) calcCoeffs(i,sampleRate,smoothed[(size_t)i].freq,smoothed[(size_t)i].gainDb,smoothed[(size_t)i].q,biquads[(size_t)i]); }
    double sampleRate=48000; bool eqOn=true; bool coeffsDirty=true;
    std::array<BandParams,5> params{ BandParams{true,100,0,1}, BandParams{true,300,0,1}, BandParams{true,1000,0,1}, BandParams{true,4000,0,1}, BandParams{true,10000,0,1} };
    std::array<BandParams,5> smoothed=params;
    std::array<Biquad,5> biquads{};
};
