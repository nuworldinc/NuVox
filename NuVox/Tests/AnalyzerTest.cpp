// AnalyzerTest -- Duke's verification harness for the Live Analyzer
// (Dec 8, Rev 2): spectrum accuracy (sine / sweep / pink noise), white
// noise-floor line truth (floor level at Att 0; the floor's sink at Att 70
// == the numeric NR readout), and the processor-level tap + floor
// passthrough. Exit 0 = all checks pass.
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>
#include <random>
#include "SpectrumAnalyzer.h"
#include "NoiseReducer.h"
#include "PluginProcessor.h"

static constexpr double SR = 48000.0;
static int failures = 0;
static void check (bool ok, const char* name, const juce::String& detail)
{
    std::printf ("[%s] %s -- %s\n", ok ? "PASS" : "FAIL", name, detail.toRawUTF8());
    if (! ok) ++failures;
}

static std::vector<float> makeSine (double freq, double amp, double seconds)
{
    int n = (int) (seconds * SR);
    std::vector<float> v ((size_t) n);
    for (int i = 0; i < n; ++i)
        v[(size_t) i] = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / SR));
    return v;
}

static void feedAnalyzer (SpectrumAnalyzer& an, const std::vector<float>& v)
{
    const int chunk = 512;
    for (size_t i = 0; i < v.size(); i += (size_t) chunk)
    {
        int n = (int) std::min ((size_t) chunk, v.size() - i);
        an.pushSamples (v.data() + i, n);
        an.update();
    }
    for (int k = 0; k < 8; ++k) an.update();   // settle the display smoothing
}

static int peakBin (SpectrumAnalyzer& an)
{
    int best = 0; float bv = -1000.0f;
    for (int b = 1; b < SpectrumAnalyzer::numBins; ++b)
        if (an.getDisplayDb (b) > bv) { bv = an.getDisplayDb (b); best = b; }
    return best;
}

int main()
{
    std::setvbuf (stdout, nullptr, _IONBF, 0);
    juce::ScopedJuceInitialiser_GUI init;
    std::mt19937 rng (1234);
    std::uniform_real_distribution<float> uni (-1.0f, 1.0f);

    // ---- 1. Sine calibration: 1 kHz at -6 dBFS -----------------------------
    {
        SpectrumAnalyzer an; an.setSampleRate (SR);
        feedAnalyzer (an, makeSine (1000.0, 0.501, 1.0));
        int pb = peakBin (an);
        double pf = an.binFrequency (pb);
        check (std::abs (pf - 1000.0) <= an.binFrequency (1), "sine 1kHz peak bin",
               "peak at " + juce::String (pf, 1) + " Hz");
        check (std::abs (an.getDisplayDb (pb) - (-6.0f)) <= 1.5f, "sine 1kHz level",
               "reads " + juce::String (an.getDisplayDb (pb), 2) + " dB (bar -6 +/-1.5)");
    }
    // ---- 2. Sweep tracking: 100 Hz / 10 kHz --------------------------------
    for (double f : { 100.0, 10000.0 })
    {
        SpectrumAnalyzer an; an.setSampleRate (SR);
        feedAnalyzer (an, makeSine (f, 0.25, 1.0));
        double pf = an.binFrequency (peakBin (an));
        double tol = std::max ((double) an.binFrequency (1), f * 0.03);
        check (std::abs (pf - f) <= tol, "sweep track", "tone " + juce::String (f, 0) + " Hz peaks at " + juce::String (pf, 1) + " Hz");
    }
    // ---- 3. Pink noise slope: -3 dB/octave +/-1.5 --------------------------
    {
        SpectrumAnalyzer an; an.setSampleRate (SR);
        // Paul Kellet pink filter, ~4 s
        std::vector<float> pink (4 * (size_t) SR);
        double b0=0,b1=0,b2=0,b3=0,b4=0,b5=0,b6=0;
        for (size_t i = 0; i < pink.size(); ++i)
        {
            double w = (double) uni (rng);
            b0 = 0.99886*b0 + w*0.0555179; b1 = 0.99332*b1 + w*0.0750759;
            b2 = 0.96900*b2 + w*0.1538520; b3 = 0.86650*b3 + w*0.3104856;
            b4 = 0.55000*b4 + w*0.5329522; b5 = -0.7616*b5 - w*0.0168980;
            double p = (b0+b1+b2+b3+b4+b5+b6 + w*0.5362) * 0.11; b6 = w*0.115926;
            pink[i] = (float) (p * 0.35);
        }
        feedAnalyzer (an, pink);
        auto bandAvg = [&] (double fc) {
            double lo = fc * 0.85, hi = fc * 1.18, sum = 0; int cnt = 0;
            for (int b = 1; b < SpectrumAnalyzer::numBins; ++b)
            { double bf = an.binFrequency (b); if (bf >= lo && bf <= hi) { sum += std::pow (10.0, an.getDisplayDb (b) / 10.0); ++cnt; } }
            return cnt ? 10.0 * std::log10 (sum / cnt) : -100.0;
        };
        double slopePerOct = (bandAvg (200.0) - bandAvg (1600.0)) / 3.0;   // 3 octaves
        check (std::abs (slopePerOct - 3.0) <= 1.5, "pink noise slope",
               juce::String (slopePerOct, 2) + " dB/octave (bar 3 +/-1.5)");
    }
    // ---- 4. White noise-floor line truth at reducer level ------------------
    auto feedHiss = [&] (NoiseReducer& nr, double seconds) {
        int n = (int) (seconds * SR);
        for (int i = 0; i < n; ++i)
            nr.processSample (uni (rng) * 0.012f);   // stationary hiss, RMS ~ -43 dBFS
    };
    auto floorMean = [] (const std::array<float, NoiseReducer::numBins>& fl) {
        double m = 0; int c = 0;
        for (int b = 8; b <= 400; ++b) { m += fl[(size_t) b]; ++c; }
        return m / c;
    };
    double meanFloor0 = 0; bool haveFloor0 = false;
    {
        NoiseReducer nr; nr.prepare (SR); nr.setHumMode (0); nr.setParameters (0.0f, 0.0f, false);
        feedHiss (nr, 5.0);
        std::array<float, NoiseReducer::numBins> fl {};
        bool valid = nr.getNoiseFloorDb (fl);
        check (valid, "noise floor published at Att 0", "after 5 s of hiss");
        if (valid)
        {
            meanFloor0 = floorMean (fl); haveFloor0 = true;
            // Per-bin Hann magnitude estimate of this hiss lands near
            // -66 dBFS; wide sanity bar (level estimate, not a ratio).
            check (meanFloor0 > -75.0 && meanFloor0 < -55.0, "Att 0 floor level sane",
                   "mean floor " + juce::String (meanFloor0, 1) + " dBFS (expected near -66)");
        }
        check (nr.getNrReductionDb() == 0.0f, "NR readout Att 0 zero", juce::String (nr.getNrReductionDb(), 3));
    }
    {
        NoiseReducer nr; nr.prepare (SR); nr.setHumMode (0); nr.setParameters (0.7f, 0.0f, false);
        feedHiss (nr, 5.0);
        std::array<float, NoiseReducer::numBins> fl {};
        bool valid = nr.getNoiseFloorDb (fl);
        check (valid, "noise floor published at Att 70", "after 5 s of hiss");
        if (valid && haveFloor0)
        {
            double sink = meanFloor0 - floorMean (fl);
            float readout = nr.getNrReductionDb();
            check (readout > 5.0f, "readout shows real reduction at Att 70", juce::String (readout, 2) + " dB");
            check (std::abs (sink - readout) <= 2.5, "white line sink == readout",
                   "floor sank " + juce::String (sink, 2) + " dB vs readout " + juce::String (readout, 2) + " dB (bar +/-2.5)");
        }
    }
    // ---- 5. Processor level: tap drains + curve passthrough -----------------
    {
        NuVoxProcessor proc;
        proc.setPlayConfigDetails (2, 2, SR, 512);
        proc.prepareToPlay (SR, 512);
        if (auto* p = proc.parameters.getRawParameterValue ("attenuation")) p->store (70.0f);
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        for (int blk = 0; blk < 480; ++blk)   // ~5 s of hiss
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                    buf.setSample (ch, i, uni (rng) * 0.012f);
            proc.processBlock (buf, midi);
        }
        float drain[8192];
        int got = proc.drainAnalyzerTap (drain, 8192);
        check (got > 0, "analyzer tap drains", juce::String (got) + " samples copied post-EQ");
        std::array<float, NoiseReducer::numBins> fl {};
        check (proc.getNoiseFloorDb (fl), "processor noise floor passthrough", "reducer 0 snapshot visible to editor");
    }

    std::printf (failures == 0 ? "ANALYZER TEST: ALL PASS\n" : "ANALYZER TEST: %d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
