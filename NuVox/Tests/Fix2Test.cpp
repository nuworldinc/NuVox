// Fix2Test — Victor's harness for the v1.1.0 FIX ROUND 2.
// Modes:
//   t2            Item 3: T2'/C3' compressor windows + silence-state trace
//   instr <wav> <att>   Items 1/2 instrumentation over a WAV (spec hiss bench):
//                       pause-bin shares, selection coverage at 0.25 vs 0.45
//                       in the 850-1050 Hz and 15.5-16.5 kHz regions,
//                       vwFloor distributions in both regions.
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>
#include <algorithm>
#include "NoiseReducer.h"
#include "Compressor.h"

static constexpr double SR = 48000.0;

//==============================================================================
static int modeT2()
{
    auto run = [](double burstSec, const char* name) {
        Compressor c; c.prepare(SR);
        c.setParameters(true, -18.0f, 3.0f, 10.0f, 100.0f, 0.0f);
        c.setWarmthEnabled(false);
        const float amp = (float)std::pow(10.0, -6.0 / 20.0); // DukeTest2 bench level
        const int burstN = (int)(burstSec * SR);
        const int totalN = burstN + (int)(3.0 * SR);
        std::vector<float> gr((size_t)totalN);
        float maxStep = 0.0f, prevGr = 0.0f; double maxSlew = 0.0;
        int silEntry = -1; int tgt01 = -1; float histEnd = 0.0f, histAt1 = -1.0f;
        for (int i = 0; i < totalN; ++i) {
            float x = (i < burstN) ? amp * std::sin(2.0f * juce::MathConstants<float>::pi * 440.0f * (float)i / (float)SR) : 0.0f;
            c.processSample(x);
            gr[(size_t)i] = c.getGR();
            float st = std::abs(gr[(size_t)i] - prevGr); prevGr = gr[(size_t)i];
            maxStep = std::max(maxStep, st); maxSlew = std::max(maxSlew, (double)st * SR);
            if (i == burstN - 1) histEnd = c.getHistory();
            if (i >= burstN) {
                if (silEntry < 0 && c.getSilenceState()) silEntry = i - burstN;
                if (tgt01 < 0 && c.getLastTargetGR() <= 0.1f) tgt01 = i - burstN;
                if (histAt1 < 0 && gr[(size_t)i] <= 1.0f) histAt1 = c.getHistory();
            }
        }
        float gr0 = gr[(size_t)(burstN - 1)];
        auto timeTo = [&](float thr) {
            for (int i = burstN; i < totalN; ++i) if (gr[(size_t)i] <= thr) return (i - burstN) / SR * 1000.0;
            return -1.0;
        };
        double t1 = timeTo(1.0f), t05 = timeTo(0.5f), t01 = timeTo(0.1f);
        float grAt1s = gr[(size_t)std::min(totalN - 1, burstN + (int)SR)];
        double drift = -1; int f0 = -1;
        for (int i = burstN; i < totalN; ++i) if (gr[(size_t)i] <= 0.5f) { f0 = i; break; }
        if (f0 > 0) {
            float mn = 1e9f, mx = -1e9f;
            for (int i = f0; i < std::min(totalN, f0 + (int)(0.5 * SR)); ++i) { mn = std::min(mn, gr[(size_t)i]); mx = std::max(mx, gr[(size_t)i]); }
            drift = mx - mn;
        }
        std::printf("%s: GR0=%.2f  t(<=1dB)=%.0f ms  t(<=0.5dB)=%.0f ms  t(<=0.1dB)=%.0f ms  GR@1.0s=%.2f dB  freezeDrift=%.2f dB  maxStep=%.4f dB maxSlew=%.1f dB/s\n",
                    name, gr0, t1, t05, t01, grAt1s, drift, maxStep, maxSlew);
        std::printf("   TRACE %s: silence-entry=%.2f ms after programme end | targetGR<=0.1 at %.2f ms | history @programme-end=%.3f @GR=1dB=%.3f\n",
                    name, silEntry / SR * 1000.0, tgt01 / SR * 1000.0, histEnd, histAt1);
        return t1;
    };
    double tb = run(0.05, "T2' burst    (50 ms)");
    double ts = run(2.0,  "T2' sustained (2 s) ");
    std::printf("ratio sustained/burst = %.2fx (bar >=1.8)\n", tb > 0 ? ts / tb : -1.0);
    // C3'(iii): pause floor, Comp on + Makeup +6 vs Comp off
    {
        juce::Random rng(4242);
        auto rms = [&](bool on, float makeup) {
            Compressor c; c.prepare(SR); c.setParameters(on, -18.0f, 3.0f, 10.0f, 100.0f, makeup); c.setWarmthEnabled(false);
            double ss = 0; int cnt = 0;
            for (int i = 0; i < (int)(2.0 * SR); ++i) {
                float x = (rng.nextFloat() * 2.0f - 1.0f);
                x *= (float)(std::pow(10.0, -55.0 / 20.0) / 0.577);
                float y = c.processSample(x);
                if (i > (int)(1.5 * SR)) { ss += (double)y * y; ++cnt; }
            }
            return 20.0 * std::log10(std::sqrt(ss / cnt) + 1e-12);
        };
        double off = rms(false, 0.0f), on = rms(true, 6.0f);
        std::printf("C3'(iii): pause floor comp OFF %.2f dBFS, comp ON + makeup +6: %.2f dBFS, rise %.2f dB (bar <=6.5)\n", off, on, on - off);
    }
    return 0;
}

//==============================================================================
static int modeInstr(const char* wavPath, float att)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(juce::File(wavPath)));
    if (!reader) { std::printf("ERROR cannot read %s\n", wavPath); return 1; }
    const int len = (int)reader->lengthInSamples;
    juce::AudioBuffer<float> buf(1, len);
    reader->read(&buf, 0, len, 0, true, false);
    NoiseReducer nr; nr.prepare(SR); nr.setHumMode(0); nr.setParameters(att, 0.0f, false);
    const float* src = buf.getReadPointer(0);
    // pause-bin shares over the hiss-only pause (7-9.5 s)
    long totAll = 0, pauseAll = 0, totHF = 0, pauseHF = 0;
    long nP = 0; double sumRawP = 0, sumCohP = 0, sumLaneP = 0;
    long nB = 0; double sumRawB = 0, sumCohB = 0, sumLaneB = 0;
    // selection coverage regions: A = bins 19..22 (850-1050 Hz), B = bins 331..352 (15.5-16.5 kHz)
    std::vector<float> vwA, vwB;
    long sel25A = 0, sel45A = 0, totA = 0, sel25B = 0, sel45B = 0, totB = 0;
    for (int i = 0; i < len; ++i) {
        nr.processSample(src[i]);
        if ((i + 1) % 256 == 0) {
            double t = (i + 1) / SR;
            bool inPause = (t >= 7.0 && t < 9.5);
            bool inBurst = (t >= 4.70 && t < 4.78) || (t >= 5.00 && t < 5.08);
            if (inPause) {
                ++nP; sumRawP += nr.dbgGuardRawCore; sumCohP += nr.dbgCohCore; sumLaneP += nr.dbgLaneCore;
                for (int b = 0; b < NoiseReducer::numBins; ++b) {
                    ++totAll; if (nr.dbgPauseBin[(size_t)b]) ++pauseAll;
                    float freq = (float)b * 46875.0f / 1000.0f; // Hz
                    if (freq >= 6000.0f && freq < 16000.0f) { ++totHF; if (nr.dbgPauseBin[(size_t)b]) ++pauseHF; }
                }
                for (int b = 19; b <= 22; ++b) {
                    vwA.push_back(nr.dbgVwFloor[(size_t)b]);
                    bool s25 = (nr.dbgVwFloor[(size_t)b] < 0.25f && nr.dbgVwH[(size_t)b] < 0.25f);
                    bool s45 = (nr.dbgVwFloor[(size_t)b] < 0.45f && nr.dbgVwH[(size_t)b] < 0.45f && nr.dbgNoiseDom[(size_t)b]);
                    if (s25) ++sel25A; if (s45) ++sel45A; ++totA;
                }
                for (int b = 331; b <= 352; ++b) {
                    vwB.push_back(nr.dbgVwFloor[(size_t)b]);
                    bool s25 = (nr.dbgVwFloor[(size_t)b] < 0.25f && nr.dbgVwH[(size_t)b] < 0.25f);
                    bool s45 = (nr.dbgVwFloor[(size_t)b] < 0.45f && nr.dbgVwH[(size_t)b] < 0.45f && nr.dbgNoiseDom[(size_t)b]);
                    if (s25) ++sel25B; if (s45) ++sel45B; ++totB;
                }
            }
            if (inBurst) { ++nB; sumRawB += nr.dbgGuardRawCore; sumCohB += nr.dbgCohCore; sumLaneB += nr.dbgLaneCore; }
        }
    }
    std::printf("INSTR att=%.0f pause(7-9.5s, %ld hops): pauseBin share ALL bins = %.1f%% | HF 6-16k = %.1f%%\n",
                att * 100, nP, totAll ? 100.0 * pauseAll / totAll : 0, totHF ? 100.0 * pauseHF / totHF : 0);
    std::printf("INSTR att=%.0f pause: mean raw-guard core=%.1f coh=%.1f lane=%.1f | bursts: raw=%.1f coh=%.1f lane=%.1f\n",
                att * 100, nP ? sumRawP / nP : 0, nP ? sumCohP / nP : 0, nP ? sumLaneP / nP : 0,
                nB ? sumRawB / nB : 0, nB ? sumCohB / nB : 0, nB ? sumLaneB / nB : 0);
    auto dist = [](std::vector<float> v, const char* nm, long s25, long s45, long tot) {
        if (v.empty()) return;
        std::sort(v.begin(), v.end());
        std::printf("INSTR region %s pause vwFloor: min=%.3f median=%.3f max=%.3f | selection @0.25 = %.1f%% @0.45(+harmBoost==0) = %.1f%% (%ld bin-hops)\n",
                    nm, v.front(), v[v.size() / 2], v.back(), tot ? 100.0 * s25 / tot : 0, tot ? 100.0 * s45 / tot : 0, tot);
    };
    dist(vwA, "850-1050Hz (bins 19-22)", sel25A, sel45A, totA);
    dist(vwB, "15.5-16.5kHz (bins 331-352)", sel25B, sel45B, totB);
    return 0;
}

int main(int argc, char* argv[])
{
    if (argc < 2) { std::printf("usage: Fix2Test t2|instr <wav> <att>\n"); return 2; }
    juce::String mode(argv[1]);
    if (mode == "t2") return modeT2();
    if (mode == "instr" && argc >= 4) return modeInstr(argv[2], (float)std::atof(argv[3]) / 100.0f);
    std::printf("unknown mode\n"); return 2;
}
