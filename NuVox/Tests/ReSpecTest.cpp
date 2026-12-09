// ReSpecTest — Victor's module-level benches for the v1.1.0 RE-SPEC round.
// Modes:
//   t2            Item 2: T2'/C3' compressor release windows (DukeTest2 method)
//   g2            Item 4: G2 on the NOISE-HELD bench (governing) + sine-held (record)
//   selfcheck     Item 1.2 self-checks: coherent burst lane timing + single-bin flicker
//   instr <wav> <att>   Item 1.2 / 3.1 instrumentation over a WAV (spec hiss bench)
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>
#include <algorithm>
#include <numeric>
#include "NoiseReducer.h"
#include "Compressor.h"
#include "GateExpander.h"

static constexpr double SR = 48000.0;

//==============================================================================
static int modeT2()
{
    auto run = [](double burstSec, const char* name) {
        Compressor c; c.prepare(SR);
        c.setParameters(true, -18.0f, 3.0f, 10.0f, 100.0f, 0.0f);
        c.setWarmthEnabled(false);
        const float amp = (float)std::pow(10.0, -6.0 / 20.0); // peak -6 dBFS -> over +12, GR ~8-9 dB region (DukeTest2 bench level)
        const int burstN = (int)(burstSec * SR);
        const int totalN = burstN + (int)(3.0 * SR);
        std::vector<float> gr((size_t)totalN);
        float maxStep = 0.0f, prevGr = 0.0f; double maxSlew = 0.0;
        for (int i = 0; i < totalN; ++i) {
            float x = (i < burstN) ? amp * std::sin(2.0f * juce::MathConstants<float>::pi * 440.0f * (float)i / (float)SR) : 0.0f;
            c.processSample(x);
            gr[(size_t)i] = c.getGR();
            float st = std::abs(gr[(size_t)i] - prevGr); prevGr = gr[(size_t)i];
            maxStep = std::max(maxStep, st); maxSlew = std::max(maxSlew, (double)st * SR);
        }
        float gr0 = gr[(size_t)(burstN - 1)];
        auto timeTo = [&](float thr) {
            for (int i = burstN; i < totalN; ++i) if (gr[(size_t)i] <= thr) return (i - burstN) / SR * 1000.0;
            return -1.0;
        };
        double t1 = timeTo(1.0f), t01 = timeTo(0.1f);
        float grAt1s = gr[(size_t)std::min(totalN - 1, burstN + (int)SR)];
        // freeze-phase drift: from first GR<=0.5 after burst end, over next 0.5 s
        double drift = -1; int f0 = -1;
        for (int i = burstN; i < totalN; ++i) if (gr[(size_t)i] <= 0.5f) { f0 = i; break; }
        if (f0 > 0) {
            float mn = 1e9f, mx = -1e9f;
            for (int i = f0; i < std::min(totalN, f0 + (int)(0.5 * SR)); ++i) { mn = std::min(mn, gr[(size_t)i]); mx = std::max(mx, gr[(size_t)i]); }
            drift = mx - mn;
        }
        std::printf("%s: GR0=%.2f  t(<=1dB)=%.0f ms  t(<=0.1dB)=%.0f ms  GR@1.0s=%.2f dB  freezeDrift=%.2f dB  maxStep=%.4f dB maxSlew=%.1f dB/s\n",
                    name, gr0, t1, t01, grAt1s, drift, maxStep, maxSlew);
        return t1;
    };
    double tb = run(0.05, "T2' burst    (50 ms)");
    double ts = run(2.0,  "T2' sustained (2 s) ");
    std::printf("ratio sustained/burst = %.2fx (bar >=1.8)\n", tb > 0 ? ts / tb : -1.0);
    // C3'(iii): pause floor, Comp on + Makeup +6 vs Comp off (steady -55 dBFS noise pause)
    {
        juce::Random rng(4242);
        auto rms = [&](bool on, float makeup) {
            Compressor c; c.prepare(SR); c.setParameters(on, -18.0f, 3.0f, 10.0f, 100.0f, makeup); c.setWarmthEnabled(false);
            double ss = 0; int cnt = 0;
            for (int i = 0; i < (int)(2.0 * SR); ++i) {
                float x = (rng.nextFloat() * 2.0f - 1.0f);
                x *= (float)(std::pow(10.0, -55.0 / 20.0) / 0.577); // white noise RMS -55 dBFS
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
static int modeG2()
{
    std::printf("kExpNoiseBiasDb shipped = %.2f\n", (double)GateExpander::kExpNoiseBiasDb);
    auto noiseHeld = [](int mode, double levelDb) {
        GateExpander g; g.prepare(SR);
        g.setParameters(true, mode, -45.0f, 30.0f, 2.0f, 0.1f, 200.0f, 150.0f);
        juce::Random rng(777);
        double target = std::pow(10.0, levelDb / 20.0);
        double acc = 0; int cnt = 0;
        for (int i = 0; i < (int)(3.0 * SR); ++i) {
            float x = (float)((rng.nextFloat() * 2.0 - 1.0) * target / 0.577);
            g.processSample(x);
            if (i > (int)(2.5 * SR)) { acc += g.getGR(); ++cnt; }
        }
        return acc / cnt;
    };
    auto sineHeld = [](int mode, double levelDb) {
        GateExpander g; g.prepare(SR);
        g.setParameters(true, mode, -45.0f, 30.0f, 2.0f, 0.1f, 200.0f, 150.0f);
        float amp = (float)std::pow(10.0, levelDb / 20.0);
        for (int i = 0; i < (int)(2.0 * SR); ++i)
            g.processSample(amp * std::sin(2.0f * juce::MathConstants<float>::pi * 440.0f * (float)i / (float)SR));
        return (double)g.getGR();
    };
    std::printf("G2 NOISE-HELD (governing): exp@-55=%.2f (bar 10+-1.5)  exp@-65=%.2f (bar 20+-2)  gate@-55=%.2f gate@-65=%.2f (bar 30 full)\n",
                noiseHeld(0, -55), noiseHeld(0, -65), noiseHeld(1, -55), noiseHeld(1, -65));
    std::printf("G2 sine-held (record only): exp@-55=%.2f  exp@-65=%.2f  gate@-55=%.2f\n",
                sineHeld(0, -55), sineHeld(0, -65), sineHeld(1, -55));
    // G4 wobble: level wobbling +-2 dB around threshold, count GR cycles
    {
        GateExpander g; g.prepare(SR);
        g.setParameters(true, 1, -45.0f, 30.0f, 2.0f, 0.1f, 200.0f, 150.0f);
        int cycles = 0; float prevGr = 0; bool rising = false;
        for (int i = 0; i < (int)(4.0 * SR); ++i) {
            double t = i / SR;
            double lvl = -45.0 + 2.0 * std::sin(2.0 * juce::MathConstants<double>::pi * 2.0 * t);
            float amp = (float)std::pow(10.0, lvl / 20.0);
            g.processSample(amp * std::sin(2.0f * juce::MathConstants<float>::pi * 440.0f * (float)i / (float)SR));
            float grNow = g.getGR();
            if (grNow > prevGr + 0.01f) rising = true;
            else if (grNow < prevGr - 0.01f && rising) { ++cycles; rising = false; }
            prevGr = grNow;
        }
        std::printf("G4 wobble cycles = %d (bar <=1)\n", cycles);
    }
    return 0;
}

//==============================================================================
static int modeSelfCheck()
{
    const int bin = 150; // 7031.25 Hz
    // --- coherent burst: hiss pause, then broadband burst at voice level ---
    {
        NoiseReducer nr; nr.prepare(SR); nr.setHumMode(0); nr.setParameters(0.70f, 0.0f, false);
        juce::Random rng(999);
        auto hissSample = [&]() { return (float)((rng.nextFloat() * 2.0 - 1.0) * std::pow(10.0, -36.0 / 20.0) / 0.577); };
        for (int i = 0; i < (int)(2.0 * SR); ++i) nr.processSample(hissSample());
        float pauseGain = nr.getLastGains()[(size_t)bin];
        std::printf("selfcheck coherent: pause gain @bin150 = %.2f dB\n", 20 * std::log10(std::max(pauseGain, 1e-6f)));
        // burst: white noise at -14 dBFS RMS (broadband-coherent), 80 ms
        int laneFirstHop = -1; float target = 0.0f;
        std::vector<float> traj;
        for (int h = 0; h < 16; ++h) {
            for (int i = 0; i < 256; ++i) nr.processSample((float)((rng.nextFloat() * 2.0 - 1.0) * std::pow(10.0, -14.0 / 20.0) / 0.577));
            traj.push_back(nr.getLastGains()[(size_t)bin]);
            if (nr.dbgLaneCore > 0 && laneFirstHop < 0) laneFirstHop = h + 1;
            target = traj.back();
        }
        auto hopsTo = [&](double tolDb) {
            double tgtDb = 20 * std::log10(std::max(target, 1e-6f));
            for (size_t h = 0; h < traj.size(); ++h)
                if (std::abs(20 * std::log10(std::max(traj[h], 1e-6f)) - tgtDb) <= tolDb) return (int)h + 1;
            return -1;
        };
        std::printf("selfcheck coherent: lane first active hop=%d (bar: by hop 2), within 2 dB of target in %d hops (bar <=6), within 0.5 dB in %d hops (bar <=10), laneCore=%d rawCore=%d\n",
                    laneFirstHop, hopsTo(2.0), hopsTo(0.5), nr.dbgLaneCore, nr.dbgGuardRawCore);
    }
    // --- single-bin flicker: same pause, one sine bin only ---
    {
        NoiseReducer nr; nr.prepare(SR); nr.setHumMode(0); nr.setParameters(0.70f, 0.0f, false);
        juce::Random rng(999);
        auto hissSample = [&]() { return (float)((rng.nextFloat() * 2.0 - 1.0) * std::pow(10.0, -36.0 / 20.0) / 0.577); };
        for (int i = 0; i < (int)(2.0 * SR); ++i) nr.processSample(hissSample());
        float pauseGain = nr.getLastGains()[(size_t)bin];
        double phase = 0;
        bool laneEverBin = false; float g6 = 0; int lastRaw = 0, lastLane = 0;
        for (int h = 0; h < 16; ++h) {
            for (int i = 0; i < 256; ++i) {
                phase += 2.0 * juce::MathConstants<double>::pi * (bin * SR / 1024.0) / SR;
                nr.processSample(hissSample() + 0.05f * (float)std::sin(phase));
            }
            if (nr.dbgLane[(size_t)bin]) laneEverBin = true;
            lastRaw = nr.dbgGuardRawCore; lastLane = nr.dbgLaneCore;
            if (h == 5) g6 = nr.getLastGains()[(size_t)bin];
        }
        std::printf("selfcheck single-bin flicker (loud sine, amp 0.05): lane active FOR BIN 150 = %s, gain @bin150 after 6 hops = %.2f dB vs pause %.2f dB, core raw=%d lane=%d (note: a bin-centred sine leaks into its +-2 Hann neighbourhood, so this stimulus is guard-coherent by the brief's local rule -- see the quiet-sine run below)\n",
                    laneEverBin ? "YES" : "no", 20 * std::log10(std::max(g6, 1e-6f)), 20 * std::log10(std::max(pauseGain, 1e-6f)), lastRaw, lastLane);
    }
    // --- TRUE single-bin flicker: quiet sine tuned so only the centre bin's
    // raw guard can fire (neighbours stay under the vwH>=0.25 test) ---
    for (float amp : { 0.004f, 0.008f, 0.016f })
    {
        NoiseReducer nr; nr.prepare(SR); nr.setHumMode(0); nr.setParameters(0.70f, 0.0f, false);
        juce::Random rng(999);
        auto hissSample = [&]() { return (float)((rng.nextFloat() * 2.0 - 1.0) * std::pow(10.0, -36.0 / 20.0) / 0.577); };
        for (int i = 0; i < (int)(2.0 * SR); ++i) nr.processSample(hissSample());
        float pauseGain = nr.getLastGains()[(size_t)bin];
        double phase = 0;
        bool laneEverBin = false; float g6 = 0, g16 = 0;
        for (int h = 0; h < 16; ++h) {
            for (int i = 0; i < 256; ++i) {
                phase += 2.0 * juce::MathConstants<double>::pi * (bin * SR / 1024.0) / SR;
                nr.processSample(hissSample() + amp * (float)std::sin(phase));
            }
            if (nr.dbgLane[(size_t)bin]) laneEverBin = true;
            if (h == 5) g6 = nr.getLastGains()[(size_t)bin];
            g16 = nr.getLastGains()[(size_t)bin];
        }
        std::printf("selfcheck flicker amp=%.3f: lane FOR BIN 150 = %s (bar: never), gain @bin150: pause %.2f dB -> 6 hops %.2f dB -> 16 hops %.2f dB (0.05/hop slow release rises slowly; the 0.55 lane would reach target in ~5 hops)\n",
                    amp, laneEverBin ? "YES" : "never", 20 * std::log10(std::max(pauseGain, 1e-6f)),
                    20 * std::log10(std::max(g6, 1e-6f)), 20 * std::log10(std::max(g16, 1e-6f)));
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
    double sumRawP = 0, sumCohP = 0, sumLaneP = 0; long nP = 0;
    double sumRawB = 0, sumCohB = 0, sumLaneB = 0; long nB = 0;
    // Item 3 instrumentation over the pause: bins 850-1050 Hz = bins 19..22
    std::vector<float> vwRegion;
    long oldSel = 0, newSel = 0, totSel = 0;
    int hop = 0;
    for (int i = 0; i < len; ++i) {
        nr.processSample(src[i]);
        if ((i + 1) % 256 == 0) {
            double t = (i + 1) / SR; ++hop;
            bool inPause = (t >= 7.0 && t < 9.5);
            bool inBurst = (t >= 4.70 && t < 4.78) || (t >= 5.00 && t < 5.08);
            if (inPause) { sumRawP += nr.dbgGuardRawCore; sumCohP += nr.dbgCohCore; sumLaneP += nr.dbgLaneCore; ++nP;
                for (int b = 19; b <= 22; ++b) {
                    vwRegion.push_back(nr.dbgVwFloor[(size_t)b]);
                    bool oldT = (nr.dbgVwFloor[(size_t)b] == 0.0f && nr.dbgVwH[(size_t)b] == 0.0f);
                    bool newT = (nr.dbgVwFloor[(size_t)b] < 0.25f && nr.dbgVwH[(size_t)b] < 0.25f);
                    if (oldT) ++oldSel; if (newT) ++newSel; ++totSel;
                } }
            if (inBurst) { sumRawB += nr.dbgGuardRawCore; sumCohB += nr.dbgCohCore; sumLaneB += nr.dbgLaneCore; ++nB; }
        }
    }
    std::printf("INSTR att=%.0f pause(7-9.5s, %ld hops): mean raw-guard core=%.1f coh=%.1f lane=%.1f\n",
                att * 100, nP, nP ? sumRawP / nP : 0, nP ? sumCohP / nP : 0, nP ? sumLaneP / nP : 0);
    std::printf("INSTR att=%.0f bursts(4.7/5.0s, %ld hops): mean raw-guard core=%.1f coh=%.1f lane=%.1f\n",
                att * 100, nB, nB ? sumRawB / nB : 0, nB ? sumCohB / nB : 0, nB ? sumLaneB / nB : 0);
    if (!vwRegion.empty()) {
        auto v = vwRegion; std::sort(v.begin(), v.end());
        std::printf("INSTR item3 region 850-1050Hz pause vwFloor: min=%.3f median=%.3f max=%.3f | old-test selection %.1f%% new-test selection %.1f%% (%ld bin-hops)\n",
                    v.front(), v[v.size() / 2], v.back(), 100.0 * oldSel / totSel, 100.0 * newSel / totSel, totSel);
    }
    return 0;
}

int main(int argc, char* argv[])
{
    if (argc < 2) { std::printf("usage: ReSpecTest t2|g2|selfcheck|instr <wav> <att>\n"); return 2; }
    juce::String mode(argv[1]);
    if (mode == "t2") return modeT2();
    if (mode == "g2") return modeG2();
    if (mode == "selfcheck") return modeSelfCheck();
    if (mode == "instr" && argc >= 4) return modeInstr(argv[2], (float)std::atof(argv[3]) / 100.0f);
    std::printf("unknown mode\n"); return 2;
}
