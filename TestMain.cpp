//==============================================================================
/**
    NuVoxTest — Duke's verification harness (Phase 3).

    Feeds the real NoiseReducer DSP a synthetic "singer in a noisy room"
    signal and measures it against the pass/fail criteria in Duke-Spec.md:

      Test signal (48 kHz, 4.5 s):
        A  0.0-1.0 s   fan/AC noise + 120 Hz hum only   (~ -30 dBFS RMS)
        B  1.0-3.5 s   voice-like harmonics + the noise (bursts 0.35 on / 0.15 off)
        C  3.5-4.5 s   noise only again

    Criteria:
      0  Unity passthrough at Attenuation 0 (validates the FFT plumbing)
      L  Latency is exactly the reported 1024 samples
      1  Noise-only passages >= 10 dB quieter (Attenuation 70)
      2  Noise *under* the voice is reduced too (>= 4 dB at inter-harmonics)
      3  Voice harmonics preserved within +-2 dB
      4  No over-gating (no level collapse inside voice bursts)
      5  No pumping (steady noise-floor output, std of 50 ms RMS < 1.5 dB)
      6  Ambience knob adds >= 3 dB extra reduction in the 150-900 Hz room band

    Prints PASS/FAIL per criterion; exit code 0 only if everything passes.
*/
#include <juce_core/juce_core.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>
#include <numeric>
#include "NoiseReducer.h"

static constexpr double SR = 48000.0;
static constexpr int LAT = NoiseReducer::fftSize;

static double rmsDb (const std::vector<float>& x, int start, int len)
{
    double s = 0.0;
    for (int i = start; i < start + len && i < (int) x.size(); ++i)
        s += (double) x[(size_t) i] * x[(size_t) i];
    double rms = std::sqrt (s / std::max (1, len));
    return 20.0 * std::log10 (std::max (rms, 1.0e-12));
}

/** DFT magnitude at an exact frequency (window length chosen so all test
    frequencies complete whole cycles — no window needed). */
static double dftMag (const std::vector<float>& x, int start, int len, double freq)
{
    double re = 0.0, im = 0.0;
    for (int i = 0; i < len; ++i)
    {
        double ph = 2.0 * juce::MathConstants<double>::pi * freq * (double) i / SR;
        re += x[(size_t) (start + i)] * std::cos (ph);
        im -= x[(size_t) (start + i)] * std::sin (ph);
    }
    return std::sqrt (re * re + im * im) / (double) len;
}

static std::vector<float> makeNoise (int n, juce::Random& rng)
{
    std::vector<float> noise ((size_t) n);
    float lp = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float white = rng.nextFloat() * 2.0f - 1.0f;
        lp += 0.12f * (white - lp);                       // fan-like, lowpassed
        float hum = 0.25f * std::sin (2.0f * juce::MathConstants<float>::pi * 120.0f * (float) i / (float) SR);
        noise[(size_t) i] = lp * 1.6f + hum * 0.12f;
    }
    // normalise to -30 dBFS RMS
    double s = 0.0;
    for (auto v : noise) s += (double) v * v;
    double cur = std::sqrt (s / n);
    double target = std::pow (10.0, -30.0 / 20.0);
    for (auto& v : noise) v = (float) (v * (target / cur));
    return noise;
}

static float voiceSample (double t)
{
    // syllabic bursts: 0.35 s on / 0.15 s off, 5 ms ramps
    double cyc = std::fmod (t, 0.5);
    double env = 1.0;
    if (cyc > 0.35) env = 0.0;
    else if (cyc > 0.345) env = (0.35 - cyc) / 0.005;
    else if (cyc < 0.005) env = cyc / 0.005;
    if (env <= 0.0) return 0.0f;
    double v = 0.0;
    for (int k = 1; k <= 30; ++k)
        v += (1.0 / k) * std::sin (2.0 * juce::MathConstants<double>::pi * 120.0 * k * t + 0.3 * k);
    return (float) (env * v * 0.22);
}

int main (int argc, char* argv[])
{
    juce::ignoreUnused (argc, argv);
    juce::Random rng (12345);
    const int n = (int) (4.5 * SR);
    auto noise = makeNoise (n, rng);

    std::vector<float> input ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        double t = i / SR;
        float v = (t >= 1.0 && t < 3.5) ? voiceSample (t - 1.0) : 0.0f;
        input[(size_t) i] = noise[(size_t) i] + v;
    }

    auto runReducer = [&] (float att, float amb, bool room)
    {
        NoiseReducer r;
        r.prepare (SR);
        r.setParameters (att, amb, room);
        std::vector<float> out = input;
        r.processBlock (out.data(), n);
        return out;
    };

    int failures = 0;
    auto report = [&] (const juce::String& name, bool pass, const juce::String& detail)
    {
        juce::Logger::writeToLog ((pass ? "PASS  " : "FAIL  ") + name + "  --  " + detail);
        if (! pass) ++failures;
    };

    // --- Test 0: unity at Attenuation 0 -------------------------------------
    {
        NoiseReducer r;
        r.prepare (SR);
        r.setParameters (0.0f, 0.0f, false);
        std::vector<float> sine ((size_t) (2.0 * SR));
        for (int i = 0; i < (int) sine.size(); ++i)
            sine[(size_t) i] = 0.4f * std::sin (2.0f * juce::MathConstants<float>::pi * 440.0f * (float) i / (float) SR);
        auto out = sine;
        r.processBlock (out.data(), (int) out.size());
        int start = (int) (1.0 * SR);
        int len = (int) (0.9 * SR);
        double diff = rmsDb (out, start, len) - rmsDb (sine, start - LAT, len);
        // ripple: 20 ms window RMS spread over the settled second
        double mn = 1e9, mx = -1e9;
        for (int s0 = start; s0 < start + len - 960; s0 += 480)
        {
            double d = rmsDb (out, s0, 960);
            mn = std::min (mn, d); mx = std::max (mx, d);
        }
        report ("0 Unity passthrough (Attenuation 0)",
                std::abs (diff) < 0.5 && (mx - mn) < 0.5,
                "level diff " + juce::String (diff, 2) + " dB, ripple " + juce::String (mx - mn, 2) + " dB");
    }

    // --- Test L: latency ------------------------------------------------------
    {
        NoiseReducer r;
        r.prepare (SR);
        r.setParameters (0.0f, 0.0f, false);
        std::vector<float> imp (8192, 0.0f);
        imp[2000] = 1.0f;
        auto out = imp;
        r.processBlock (out.data(), (int) out.size());
        int first = -1;
        for (int i = 0; i < (int) out.size(); ++i)
            if (std::abs (out[(size_t) i]) > 1.0e-5f) { first = i; break; }

        int measured = (first >= 0) ? first - 2000 : -1;
        report ("L Latency == reported 1024 samples", measured == LAT,
                "measured " + juce::String (measured) + " samples");
    }

    // --- Main run: Attenuation 70, Ambience 0, Noise mode ---------------------
    auto out = runReducer (0.70f, 0.0f, false);
    auto inAt  = [&] (double t) { return (int) (t * SR); };
    auto outAt = [&] (double t) { return (int) (t * SR) + LAT; };

    // Criterion 1: noise-only reduction (settled parts of A and C)
    {
        double inA = rmsDb (input, inAt (0.35), inAt (0.6));
        double outA = rmsDb (out, outAt (0.35), inAt (0.6));
        double inC = rmsDb (input, inAt (3.9), inAt (0.55));
        double outC = rmsDb (out, outAt (3.9), inAt (0.55));
        double red = std::min (inA - outA, inC - outC);
        report ("1 Noise reduced >= 10 dB (noise-only)", red >= 10.0,
                "A: " + juce::String (inA - outA, 1) + " dB, C: " + juce::String (inC - outC, 1) + " dB");
    }

    // Criteria 2 & 3: steady burst window 2.03-2.33 s (inside a voice burst)
    {
        int len = (int) (0.30 * SR);
        int is = inAt (2.03), os = outAt (2.03);
        double harmIn = 0.0, harmOut = 0.0;
        for (int k = 1; k <= 25; ++k)
        {
            harmIn += dftMag (input, is, len, 120.0 * k);
            harmOut += dftMag (out, os, len, 120.0 * k);
        }
        double voiceDiff = 20.0 * std::log10 (harmOut / std::max (harmIn, 1.0e-12));
        report ("3 Voice harmonics preserved within +-2 dB", std::abs (voiceDiff) <= 2.0,
                "diff " + juce::String (voiceDiff, 2) + " dB");

        double interIn = 0.0, interOut = 0.0;
        for (int k = 8; k <= 40; ++k)
        {
            double f = 120.0 * (k + 0.5);
            interIn += dftMag (input, is, len, f);
            interOut += dftMag (out, os, len, f);
        }
        double interRed = 20.0 * std::log10 (interIn / std::max (interOut, 1.0e-12));
        report ("2 Noise under the voice reduced >= 4 dB", interRed >= 4.0,
                "inter-harmonic reduction " + juce::String (interRed, 1) + " dB");
    }

    // Criterion 4: no over-gating inside bursts
    {
        // burst "on" spans in segment B (t from 1.0): [1.0,1.35],[1.5,1.85],[2.0,2.35],[2.5,2.85],[3.0,3.35]
        std::vector<double> winDb;
        const double bursts[][2] = { {1.03, 1.32}, {1.53, 1.82}, {2.03, 2.32}, {2.53, 2.82}, {3.03, 3.32} };
        for (auto& b : bursts)
            for (double t = b[0]; t + 0.01 < b[1]; t += 0.01)
                winDb.push_back (rmsDb (out, outAt (t), (int) (0.01 * SR)));
        auto sorted = winDb;
        std::sort (sorted.begin(), sorted.end());
        double median = sorted[sorted.size() / 2];
        double worst = sorted.front();
        report ("4 No over-gating (no collapse inside bursts)", worst > median - 20.0,
                "median " + juce::String (median, 1) + " dB, worst window " + juce::String (worst, 1) + " dB");
    }

    // Criterion 5: no pumping in noise-only tail
    {
        std::vector<double> vals;
        for (double t = 3.95; t + 0.05 < 4.45; t += 0.05)
            vals.push_back (rmsDb (out, outAt (t), (int) (0.05 * SR)));
        double mean = std::accumulate (vals.begin(), vals.end(), 0.0) / (double) vals.size();
        double var = 0.0;
        for (auto v : vals) var += (v - mean) * (v - mean);
        double sd = std::sqrt (var / (double) vals.size());
        report ("5 No pumping (noise floor steady)", sd < 1.5,
                "50 ms RMS std " + juce::String (sd, 2) + " dB");
    }

    // Criterion 6: ambience adds reduction in the room band
    {
        // room-band energy: DFT sum 150-900 Hz over the noise-only tail
        auto bandEnergy = [&] (const std::vector<float>& x, int start)
        {
            double e = 0.0;
            int len = (int) (0.30 * SR);
            for (double f = 150.0; f <= 900.0; f += 30.0)
            {
                double m = dftMag (x, start, len, f);
                e += m * m;
            }
            return 10.0 * std::log10 (e + 1.0e-18);
        };
        auto outAmb0 = runReducer (0.50f, 0.0f, false);
        auto outAmb85 = runReducer (0.50f, 0.85f, false);
        int is = inAt (4.05);
        double red0 = bandEnergy (input, is) - bandEnergy (outAmb0, is + LAT);
        double red85 = bandEnergy (input, is) - bandEnergy (outAmb85, is + LAT);
        report ("6 Ambience adds >= 3 dB room-band reduction", (red85 - red0) >= 3.0,
                "band reduction ambience 0: " + juce::String (red0, 1)
                    + " dB, ambience 85: " + juce::String (red85, 1) + " dB");
    }

    juce::Logger::writeToLog (failures == 0 ? "ALL CRITERIA PASSED" : (juce::String (failures) + " CRITERIA FAILED"));
    return failures == 0 ? 0 : 1;
}
