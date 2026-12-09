#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <vector>
#include <cmath>

//==============================================================================
// SpectrumAnalyzer -- Live Analyzer (Dec 8, Duke's spec): editor-thread-only
// real-time spectrum for the EQ graph. The audio thread does nothing but copy
// post-EQ samples into the processor's lock-free FIFO; every FFT runs here,
// on the message thread, driven by the editor's 24 Hz timer.
//
// 2048-point FFT, Hann window, 50% overlap. Per-bin display smoothing:
// fast rise (0.55) so transients register, slow fall (0.10) so the shape
// hangs long enough to read -- no jitter, no peak-hold stack.
// Calibration: a sine of amplitude A reads ~20*log10(A) dB at its peak bin
// (window-sum normalised), floor -100 dB.
class SpectrumAnalyzer
{
public:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize  = 1 << fftOrder;        // 2048
    static constexpr int numBins  = fftSize / 2 + 1;      // 1025
    static constexpr float floorDb = -100.0f;

    SpectrumAnalyzer() : fft (fftOrder)
    {
        for (int i = 0; i < fftSize; ++i)
        {
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi
                                                         * (float) i / (float) (fftSize - 1));
            windowSum += window[(size_t) i];
        }
        displayDb.fill (floorDb);
        fftData.fill (0.0f);
    }

    void setSampleRate (double sr) { sampleRate = sr; }
    double getSampleRate() const { return sampleRate; }
    float binFrequency (int bin) const { return (float) ((double) bin * sampleRate / (double) fftSize); }

    // Message-thread only. Appends samples drained from the processor FIFO.
    void pushSamples (const float* data, int n)
    {
        stream.insert (stream.end(), data, data + n);
        // Bound memory if the editor stalls: keep at most ~1 s of backlog.
        const size_t cap = 65536;
        if (stream.size() > cap)
            stream.erase (stream.begin(), stream.begin() + (long) (stream.size() - cap));
    }

    // Runs every complete FFT frame currently available (hop = fftSize/2).
    void update()
    {
        while (stream.size() >= (size_t) fftSize)
        {
            fftData.fill (0.0f);
            for (int i = 0; i < fftSize; ++i)
                fftData[(size_t) i] = stream[(size_t) i] * window[(size_t) i];
            fft.performFrequencyOnlyForwardTransform (fftData.data());
            const float norm = 2.0f / windowSum;   // Hann coherent-gain correction
            for (int b = 0; b < numBins; ++b)
            {
                // JUCE's frequency-only transform writes the bin magnitudes
                // directly into fftData[0..fftSize/2] (abs of the complex bins).
                float mag = fftData[(size_t) b];
                float db = juce::Decibels::gainToDecibels (mag * norm, floorDb);
                float prev = displayDb[(size_t) b];
                float coeff = (db > prev) ? 0.55f : 0.10f;   // fast rise, slow fall (per 24 Hz frame)
                displayDb[(size_t) b] = prev + coeff * (db - prev);
            }
            stream.erase (stream.begin(), stream.begin() + fftSize / 2);
        }
        // Silence / no signal: let the shape fall toward the floor so a
        // stopped transport doesn't freeze a stale spectrum on the face.
        if (stream.empty())
            for (int b = 0; b < numBins; ++b)
                displayDb[(size_t) b] += 0.10f * (floorDb - displayDb[(size_t) b]);
    }

    float getDisplayDb (int bin) const
    {
        return displayDb[(size_t) juce::jlimit (0, numBins - 1, bin)];
    }

    // Interpolated display level at an arbitrary frequency (for log-axis plots).
    float getDisplayDbAt (double freqHz) const
    {
        double binPos = freqHz * (double) fftSize / sampleRate;
        int b0 = juce::jlimit (0, numBins - 1, (int) std::floor (binPos));
        int b1 = juce::jlimit (0, numBins - 1, b0 + 1);
        float frac = (float) (binPos - std::floor (binPos));
        return displayDb[(size_t) b0] + frac * (displayDb[(size_t) b1] - displayDb[(size_t) b0]);
    }

private:
    juce::dsp::FFT fft;
    double sampleRate = 48000.0;
    float windowSum = 0.0f;
    std::array<float, fftSize> window {};
    std::array<float, 2 * fftSize> fftData {};   // frequency-only FFT needs 2x room (interleaved complex)
    std::array<float, numBins> displayDb {};
    std::vector<float> stream;
};
