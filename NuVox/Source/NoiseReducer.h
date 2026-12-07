Chat — Chinana










NoiseReducer.h — the fixed file
#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <cmath>
#include <algorithm>

//==============================================================================
/**
    NuVox NoiseReducer — one channel of adaptive spectral noise reduction.

    How it works (Victor's engineering notes, Duke-approved approach):

    - Short-time Fourier transform: 1024-point FFT, Hann window, hop 256
      (75% overlap), window applied on analysis AND synthesis, overlap-add.
      With a Hann window at 75% overlap the squared-window overlap sum is a
      constant 1.5, so the output is scaled by 1/1.5. Total latency is one
      FFT frame: 1024 samples (~21 ms at 48 kHz) — reported honestly to the
      host, never hidden.

    - Noise estimate: per-bin magnitude tracker that adapts continuously —
      there is NO "learn a fingerprint" step, matching the C-Vox behaviour
      Duke specified. A bin only updates its noise estimate while it looks
      noise-dominated (magnitude below ~2x the current estimate), so a loud
      voice does not teach the tracker that the voice is "noise". Estimates
      fall quickly toward new, quieter noise and rise slowly toward louder
      noise.

    - Gain: power-domain spectral subtraction with over-subtraction,
          outMag^2 = max( mag^2 - overSub * noise^2 , floor^2 * mag^2 )
      computed on two paths — a broadband noise path and a room-band path —
      with each knob (Attenuation / Ambience) applied as an exponent on its
      own path's gain, so a knob at 0 is true unity for that path. A
      bias-compensation factor (x1.9) corrects the tracker's low-side
      bias, and "voice protection" blends gain back toward unity in bins
      the voice clearly dominates. Because the gain is SNR-based per bin,
      loud voice harmonics sit near unity while noise-dominated bins are
      pulled down — reduction happens *under* the voice too, not just in
      the gaps. This is suppression, not a gate.

    - "Ambience": extra over-subtraction weighted to the room band
      (roughly 150-900 Hz, where room tone / boxiness lives), with a deeper
      floor inside that band. In Room mode the band widens (100-1200 Hz)
      and the ambience effect is scaled up.

    - Musical-noise control: gains are smoothed across frequency (3-bin
      average) and across time (fast attack / slow release per bin), which
      is what keeps the result free of chirping, chopping and pumping.

    Phase is reused from the input (standard for this class of processor).

    Streaming alignment: one sample in, one sample out per call. A frame
    that completes after input sample T covers inputs [T-fftSize+1, T];
    with a latency of exactly fftSize those samples are due at stream
    positions [T+1, T+fftSize], i.e. starting at the accumulator's next
    unread slot. Absolute counters (samplesIn) keep this exact.
*/
class NoiseReducer
{
public:
    static constexpr int fftOrder = 10;
    static constexpr int fftSize  = 1 << fftOrder;   // 1024
    static constexpr int hopSize  = fftSize / 4;     // 256
    static constexpr int numBins  = fftSize / 2 + 1;

    NoiseReducer() : fft (fftOrder)
    {
        for (int i = 0; i < fftSize; ++i)
            window[(size_t) i] = 0.5f - 0.5f * std::cos (2.0f * juce::MathConstants<float>::pi
                                                         * (float) i / (float) (fftSize - 1));
        reset();
    }

    void prepare (double newSampleRate)
    {
        sampleRate = newSampleRate;
        reset();
    }

    void reset()
    {
        history.fill (0.0f);
        hopBuf.fill (0.0f);
        outAccum.fill (0.0f);
        fftIn.fill ({ 0.0f, 0.0f });
        fftOut.fill ({ 0.0f, 0.0f });
        noiseEst.fill (0.0f);
        broadbandFloor = 0.0f;
        smoothGain.fill (1.0f);
        lastMag.fill (0.0f);
        lastGain.fill (1.0f);
        hopPos = 0;
        samplesIn = 0;
        frameCount = 0;
        settleFrames = 0;
    }

    int getLatencySamples() const { return fftSize; }

    /** attenuation / ambience: 0..1. roomMode: false = Noise, true = Room. */
    void setParameters (float attenuationIn, float ambienceIn, bool roomModeIn)
    {
        attenuation = juce::jlimit (0.0f, 1.0f, attenuationIn);
        ambience    = juce::jlimit (0.0f, 1.0f, ambienceIn);
        roomMode    = roomModeIn;
    }

    float processSample (float input)
    {
        // Read-then-stage keeps samplesIn == samples emitted at frame time.
        int readSlot = (int) (samplesIn % fftSize);
        float output = outAccum[(size_t) readSlot];
        outAccum[(size_t) readSlot] = 0.0f;

        hopBuf[(size_t) hopPos] = input;
        ++samplesIn;

        if (++hopPos == hopSize)
        {
            hopPos = 0;
            std::move (history.begin() + hopSize, history.end(), history.begin());
            std::copy (hopBuf.begin(), hopBuf.end(), history.begin() + (fftSize - hopSize));
            processFrame();
        }
        return output;
    }

    void processBlock (float* data, int numSamples)
    {
        for (int i = 0; i < numSamples; ++i)
            data[i] = processSample (data[i]);
    }

    // For the editor display / tests
    const std::array<float, numBins>& getLastMagnitudes() const { return lastMag; }
    const std::array<float, numBins>& getLastGains() const { return lastGain; }
    const std::array<float, numBins>& getNoiseEstimate() const { return noiseEst; }

private:
    void processFrame()
    {
        // NOTE: JUCE 8's fallback FFT engine corrupts data when input and
        // output buffers alias, so forward and inverse transforms always
        // ping-pong between two distinct buffers (verified empirically:
        // in-place roundtrip error was ~4e10, out-of-place was exact).
        for (int i = 0; i < fftSize; ++i)
            fftIn[(size_t) i] = { history[(size_t) i] * window[(size_t) i], 0.0f };

        fft.perform (fftIn.data(), fftOut.data(), false);

        std::array<float, numBins> mag;
        for (int b = 0; b < numBins; ++b)
        {
            mag[(size_t) b] = std::abs (fftOut[(size_t) b]);
            lastMag[(size_t) b] = mag[(size_t) b];
        }

        // Learning gate (v1.0.1 fix): measure the frame's own level from the
        // time-domain history. A frame that is digital silence or the dead
        // head of a fade-in carries NO noise information — in v1.0.0 those
        // frames filled the settle window, the tracker locked its estimates
        // at zero, and the plugin then passed audio through untouched for
        // the whole file. Silent frames now never touch the estimate and
        // never count toward the settle window: learning waits until real
        // signal has actually arrived. The threshold (-80 dBFS RMS) sits far
        // above digital silence / dither and far below any real room tone.
        double sumSq = 0.0;
        for (int i = 0; i < fftSize; ++i)
            sumSq += (double) history[(size_t) i] * (double) history[(size_t) i];
        const float frameRms = (float) std::sqrt (sumSq / (double) fftSize);
        const bool frameAudible = frameRms > 1.0e-4f;   // -80 dBFS

        updateNoiseEstimate (mag, frameAudible);
        if (frameAudible)
            updateBroadbandFloor (mag);
        applyGains (mag);

        fft.perform (fftOut.data(), fftIn.data(), true);

        // JUCE 8's inverse FFT already includes the 1/fftSize normalisation,
        // so the only extra scale is 1/1.5 for the squared-Hann overlap-add
        // constant at 75% overlap.
        const float scale = 1.0f / 1.5f;
        int base = (int) (samplesIn % fftSize);   // next unread slot
        for (int i = 0; i < fftSize; ++i)
        {
            float s = fftIn[(size_t) i].real() * scale * window[(size_t) i];
            outAccum[(size_t) ((base + i) % fftSize)] += s;
        }
        ++frameCount;
    }

    void updateNoiseEstimate (const std::array<float, numBins>& mag, bool frameAudible)
    {
        // Silent frames teach nothing: hold the estimate exactly as it is.
        if (! frameAudible)
            return;

        const bool settling = settleFrames < 4;
        if (settling)
            ++settleFrames;

        for (int b = 0; b < numBins; ++b)
        {
            float m = mag[(size_t) b];
            float n = noiseEst[(size_t) b];
            if (settling) // fast initial settle — still no user "learn" step
            {
                noiseEst[(size_t) b] = (n == 0.0f) ? m : n + 0.5f * (m - n);
                continue;
            }
            // Only learn from bins that look noise-dominated, so the voice
            // does not pollute the estimate.
            if (m < 2.0f * n || n == 0.0f)
            {
                float rate = (m < n) ? 0.06f : 0.004f;  // fall gently, rise very slowly
                noiseEst[(size_t) b] = n + rate * (m - n);
            }
        }
    }

    // Broadband floor (Dec 7 fix — "knobs do nothing in the DAW"):
    // the per-bin tracker alone leaves real-world noise almost untouched.
    // Trained on loud material, many bins hold estimates far below the
    // actual noise that appears in a gap (different spectrum), so those
    // bins pass at gain ~1 and the total reduction on a real track
    // measured only ~5 dB at Attenuation 100 and ~0.3 dB on loud
    // sections — inaudible, exactly as Sonny reported from Pro Tools.
    // The 20th percentile of a frame's bin magnitudes is noise-dominated
    // in almost any real signal, so tracking its slow minimum (fall
    // fairly fast, rise very slowly, audible frames only — the v1.0.1
    // silent-frame gate still applies) yields a floor that follows the
    // room rather than the voice, and the noise path never subtracts
    // against less than this floor.
    void updateBroadbandFloor (const std::array<float, numBins>& mag)
    {
        std::array<float, numBins> sorted = mag;
        const int k = numBins / 5;
        std::nth_element (sorted.begin(), sorted.begin() + k, sorted.end());
        float p = sorted[(size_t) k];
        if (broadbandFloor == 0.0f) { broadbandFloor = p; return; }
        float rate = (p < broadbandFloor) ? 0.10f : 0.002f;
        broadbandFloor += rate * (p - broadbandFloor);
    }

    float bandWeight (int bin) const
    {
        float freq = (float) bin * (float) sampleRate / (float) fftSize;
        float lo = roomMode ? 100.0f : 150.0f;
        float hi = roomMode ? 1200.0f : 900.0f;
        if (freq <= lo * 0.5f || freq >= hi * 2.0f)
            return 0.0f;
        if (freq >= lo && freq <= hi)
            return 1.0f;
        float f = std::log2 (freq);
        float flo = std::log2 (lo), fhi = std::log2 (hi);
        if (f < flo) return juce::jlimit (0.0f, 1.0f, 1.0f - (flo - f));
        return juce::jlimit (0.0f, 1.0f, 1.0f - (f - fhi));
    }

    void applyGains (const std::array<float, numBins>& mag)
    {
        std::array<float, numBins> gain;

        // The tracker follows the low side of the noise's natural fluctuation
        // (minimum-statistics behaviour), so the estimate is biased low.
        // Standard fix (Martin / Cohen): a bias compensation factor.
        const float bias = 1.9f;

        // Two independent reduction paths, each with its own knob as an
        // exponent — so Attenuation 0 = true unity, Ambience 0 = no room
        // reduction, and each knob scales its own path's depth in dB.
        const float overA = 3.5f;                                  // noise path over-subtraction
        const float floorA = std::pow (10.0f, -36.0f / 20.0f);     // noise path floor
        const float overB = 3.5f;                                  // room path over-subtraction
        const float floorB = std::pow (10.0f, -40.0f / 20.0f);     // room path floor (deepened from -30 dB, Dec 7 fix)
        const float ambExp = roomMode ? std::min (1.0f, ambience * 1.5f) : ambience;

        for (int b = 0; b < numBins; ++b)
        {
            float m = mag[(size_t) b];
            float n = noiseEst[(size_t) b] * bias;
            float bw = bandWeight (b);

            auto subGain = [m] (float over, float fl, float nn)
            {
                if (m <= 1.0e-9f) return 1.0f;
                float outPow = m * m - over * nn * nn;
                return std::sqrt (std::max (outPow, fl * fl * m * m)) / m;
            };

            // Voice protection: in bins the voice clearly dominates
            // (high SNR), blend the gain back toward unity — subtraction
            // error there can only eat the voice, not reveal more of it.
            // Dec 7 fix: the blend was 0.75 across SNR 3..8, which on
            // real material (most energy bins qualify) neutralised both
            // paths almost completely — measured 0.29 dB of change on
            // loud sections for Attenuation 0 -> 100. It is now 0.60
            // across SNR 3..8, plus a hard rescue above SNR 16: only
            // unmistakably voice-owned bins are
            // rescued, and only partially.
            auto protect = [m] (float g, float n)
            {
                if (n <= 1.0e-9f) return g;
                float snr = m / n;
                float p = juce::jlimit (0.0f, 1.0f,
                                        (std::log (snr) - std::log (3.0f))
                                            / (std::log (8.0f) - std::log (3.0f)));
                float out = g + (1.0f - g) * p * 0.60f;
                // Hard rescue for unmistakable voice harmonics (SNR > 16):
                // a bin that far above the noise estimate is the voice
                // itself, and eating it fails Duke's +-2 dB harmonic bar.
                if (snr > 16.0f)
                    out = out + (1.0f - out) * 0.6f;
                return out;
            };

            // Noise path subtracts against the stronger of the per-bin
            // estimate and the broadband floor (see updateBroadbandFloor).
            // The floor term fades out as the bin's own SNR rises, so
            // genuine voice harmonics keep the old, gentler behaviour
            // (Duke's +-2 dB harmonic bar passed by only 0.05 dB before
            // this fix; the unfaded floor term broke it by 0.06 dB).
            float snrBin = (n > 1.0e-9f) ? m / n : 999.0f;
            float wFloor = 1.0f / (1.0f + std::pow (snrBin / 4.0f, 2.0f));
            float nA = std::max (n, wFloor * 0.85f * broadbandFloor * bias);
            float gA = protect (subGain (overA, floorA, nA), nA);
            float g = std::pow (juce::jlimit (0.0f, 1.0f, gA), attenuation);

            if (bw > 0.0f && ambExp > 0.0f)
            {
                float gB = protect (subGain (overB, floorB, n), n);
                float gBand = 1.0f - bw * (1.0f - juce::jlimit (0.0f, 1.0f, gB));
                g *= std::pow (gBand, ambExp);
            }
            gain[(size_t) b] = juce::jlimit (0.0f, 1.0f, g);
        }

        // Smooth across frequency (3-bin average) to fight musical noise.
        std::array<float, numBins> sm;
        for (int b = 0; b < numBins; ++b)
        {
            float a = gain[(size_t) std::max (0, b - 1)];
            float c = gain[(size_t) std::min (numBins - 1, b + 1)];
            sm[(size_t) b] = (a + 2.0f * gain[(size_t) b] + c) * 0.25f;
        }

        // Smooth across time: quicker to reduce, slower to open back up.
        for (int b = 0; b < numBins; ++b)
        {
            float prev = smoothGain[(size_t) b];
            float target = sm[(size_t) b];
            float coeff = (target < prev) ? 0.40f : 0.08f;
            float g = prev + coeff * (target - prev);
            smoothGain[(size_t) b] = g;
            lastGain[(size_t) b] = g;

            fftOut[(size_t) b] *= g;
            // Keep the negative-frequency half a true conjugate mirror, or
            // the inverse transform's real part is wrong.
            if (b > 0 && b < fftSize / 2)
                fftOut[(size_t) (fftSize - b)] = std::conj (fftOut[(size_t) b]);
        }
    }

    juce::dsp::FFT fft;
    double sampleRate = 48000.0;
    float attenuation = 0.7f, ambience = 0.0f;
    bool roomMode = false;

    std::array<float, fftSize> window {};
    std::array<float, fftSize> history {};     // last fftSize samples, linear
    std::array<float, hopSize> hopBuf {};      // staging for the newest hop
    std::array<float, fftSize> outAccum {};    // overlap-add accumulator (circular)
    std::array<juce::dsp::Complex<float>, fftSize> fftIn {};
    std::array<juce::dsp::Complex<float>, fftSize> fftOut {};
    std::array<float, numBins> noiseEst {};
    float broadbandFloor = 0.0f;
    std::array<float, numBins> smoothGain {};
    std::array<float, numBins> lastMag {};
    std::array<float, numBins> lastGain {};
    int hopPos = 0;
    long samplesIn = 0;
    long frameCount = 0;
    int settleFrames = 0;   // settle frames gathered from AUDIBLE frames only
};

