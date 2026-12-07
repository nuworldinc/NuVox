//==============================================================================
/**
    NuVoxStartupTest — Duke's v1.0.1 regression check for the startup bug.

    v1.0.0 failure: on any file that starts with digital silence (or a
    fade-in), the noise tracker's settle window filled with silent frames,
    its estimates locked at zero, and the plugin passed the whole file
    through untouched (bit-transparent at every Attenuation setting).

    This harness feeds the real NoiseReducer DSP a signal with a 0.5 s
    DIGITAL SILENCE head, then fan noise, then voice-like bursts over the
    noise, then noise again — the shape of Sonny's Nov 29 phone video.
    Pass criteria (Attenuation 70, Ambience 0, Noise mode):

      S1  The plugin ENGAGES after a silent head: the noise-only passage
          after the silence is reduced by >= 10 dB (same bar as Duke's
          bench criterion 1, which the signal would pass with no head).
      S2  The output is NOT bit-transparent in that passage (max abs diff
          vs input > 1e-3) — v1.0.0's exact failure signature.
      S3  Voice harmonics in the burst section are preserved within
          +-2 dB (same bar as criterion 3).

    Exit code 0 only if all three pass.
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

int main()
{
    juce::Random rng (12345);
    const int silenceLen = (int) (0.5 * SR);
    const int noiseLen   = (int) (1.0 * SR);
    const int voiceLen   = (int) (2.5 * SR);
    const int tailLen    = (int) (1.0 * SR);
    const int total = silenceLen + noiseLen + voiceLen + tailLen;

    // Fan-like noise at -30 dBFS RMS (same recipe as the bench harness).
    std::vector<float> noise ((size_t) total);
    float lp = 0.0f;
    for (int i = 0; i < total; ++i)
    {
        float white = rng.nextFloat() * 2.0f - 1.0f;
        lp += 0.12f * (white - lp);
        float hum = 0.25f * std::sin (2.0f * juce::MathConstants<float>::pi * 120.0f * (float) i / (float) SR);
        noise[(size_t) i] = lp * 1.6f + hum * 0.12f;
    }
    {
        double s = 0.0;
        for (auto v : noise) s += (double) v * v;
        double cur = std::sqrt (s / total);
        double target = std::pow (10.0, -30.0 / 20.0);
        for (auto& v : noise) v = (float) (v * (target / cur));
    }

    std::vector<float> input ((size_t) total, 0.0f);   // 0.5 s of true digital silence first
    for (int i = silenceLen; i < total; ++i)
        input[(size_t) i] = noise[(size_t) i];

    // Voice-like bursts (0.35 on / 0.15 off, harmonics of 110 Hz) in the voice section.
    const int vStart = silenceLen + noiseLen;
    for (int i = 0; i < voiceLen; ++i)
    {
        double t = (double) i / SR;
        double cyc = std::fmod (t, 0.5);
        double env = 0.0;
        if (cyc < 0.35)
        {
            double r = std::min (cyc / 0.005, 1.0);
            double f = std::min ((0.35 - cyc) / 0.005, 1.0);
            env = std::min (r, f);
        }
        double v = 0.0;
        for (int h = 1; h <= 6; ++h)
            v += (0.5 / h) * std::sin (2.0 * juce::MathConstants<double>::pi * 110.0 * h * t);
        input[(size_t) (vStart + i)] += (float) (0.35 * env * v);
    }

    NoiseReducer nr;
    nr.prepare (SR);
    nr.setParameters (0.70f, 0.0f, false);
    std::vector<float> out ((size_t) total);
    for (int i = 0; i < total; ++i)
        out[(size_t) i] = nr.processSample (input[(size_t) i]);

    // Noise-only passage AFTER the silent head: 0.3-0.9 s into the noise
    // section (output is delayed by LAT, so compare aligned windows).
    const int nStart = silenceLen + (int) (0.3 * SR);
    const int nLen = (int) (0.6 * SR);
    double inDb  = rmsDb (input, nStart, nLen);
    double outDb = rmsDb (out, nStart + LAT, nLen);
    double reduction = inDb - outDb;

    double maxDiff = 0.0;
    for (int i = 0; i < nLen; ++i)
        maxDiff = std::max (maxDiff, (double) std::abs (out[(size_t) (nStart + LAT + i)] - input[(size_t) (nStart + i)]));

    // Voice harmonic check: middle of an "on" burst, 110 Hz x 3 = 330 Hz.
    const int bStart = vStart + (int) (0.1 * SR);
    const int bLen = 4800;   // whole cycles of every 110 Hz harmonic
    double harmIn  = dftMag (input, bStart, bLen, 330.0);
    double harmOut = dftMag (out, bStart + LAT, bLen, 330.0);
    double harmDiffDb = 20.0 * std::log10 (std::max (harmOut, 1e-12) / std::max (harmIn, 1e-12));

    bool s1 = reduction >= 10.0;
    bool s2 = maxDiff > 1.0e-3;
    bool s3 = std::abs (harmDiffDb) <= 2.0;

    std::printf ("PASS/FAIL report — NuVox startup test (silent-head file)\n");
    std::printf ("%s  S1 Plugin engages after silent head (noise -%.1f dB)  --  reduction %.1f dB (bar >= 10)\n",
                 s1 ? "PASS" : "FAIL", -inDb, reduction);
    std::printf ("%s  S2 Output not bit-transparent in noise passage  --  max abs diff %.4f (bar > 0.001)\n",
                 s2 ? "PASS" : "FAIL", maxDiff);
    std::printf ("%s  S3 Voice harmonics preserved after silent head  --  diff %+.2f dB (bar +-2)\n",
                 s3 ? "PASS" : "FAIL", harmDiffDb);
    std::printf ("%s\n", (s1 && s2 && s3) ? "ALL STARTUP CRITERIA PASSED" : "STARTUP CRITERIA FAILED");
    return (s1 && s2 && s3) ? 0 : 1;
}
