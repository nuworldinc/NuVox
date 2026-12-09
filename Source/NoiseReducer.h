#pragma once

#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>
#include "HumRemover.h"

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

    // ReSpec Item 1.3: path-H top-of-knob depth coefficients (Att^2 laws in
    // applyGains). Starting values 7.0 / 20.0 per the ReSpec Brief; final
    // shipped values are the smallest pair inside A_H in [5,9], B_H in [16,28]
    // meeting the lane-off bench targets -- see Victor-Build-Notes-ReSpec.md.
    static constexpr float kAH = 9.0f;
    static constexpr float kBH = 28.0f;
    // ReSpec Item 1.2: sibilance core band for the frame coherence rule
    // (bins 107..256 = 5.02-12.0 kHz at 48 kHz) and its count threshold K.
    static constexpr int kCoreLo = 107, kCoreHi = 256, kFrameK = 60;
    // Fix Round 3 Step Zero: the selection threshold REVERTS to 0.25, its
    // re-spec value. Round 2's Item 2 widening to 0.45 is REVOKED by
    // Marcus's approved Fix Round 3 plan: measured in round 2, the 0.45
    // selection doubled coverage yet barely moved the H3 peaks and cost
    // H1 0.59 / 0.95 dB of pause depth -- do not re-try the widening.
    static constexpr float kSelectThresh = 0.25f;   // Fix Round 3 Step Zero
    // Fix Round 3 Items H1/H3 (Duke Fix Round 3 Brief SS3/SS4): frame-level
    // pause-state constants. kPauseLineDb carries the same VALUE as
    // kReadoutPauseLineDb but is a separate constant -- the readout's
    // constant and logic are not touched by this round.
    static constexpr float kPauseLineDb      = -34.0f;  // whole-frame pause line (SS1.1)
    static constexpr int   kDeepConfirmHops  = 94;      // ~501 ms: SS1.1 -- no phrase-internal gap reaches it; every true pause exceeds it 2.6x
    static constexpr int   kTonConfirmHops   = 47;      // ~251 ms: SS4 tonality confirmation (the readout's proven 250 ms)
    static constexpr float kDeepScale        = 0.85f;   // voice-weight scale-down at full deepening (SS1.4 prototype value -- do not retune)
    static constexpr float kAmbSnrLo         = 1.7f;    // ambiguous band, SS1.2 (vwFloor ~ 0.25)
    static constexpr float kAmbSnrHi         = 5.0f;    // ambiguous band, SS1.2 (vwFloor ~ 0.77)
    static constexpr float kTonFloorDb = 2.0f;   // SS4.1: prominence below this is not a peak
    static constexpr float kTonCapDb   = 8.0f;   // SS4.1: maximum excess suppression (prototype value -- do not retune)
    static constexpr float kTonTauSec  = 0.250f; // SS4.1: tonAvg EMA tau -- the persistence window
    static constexpr int   kSmConfirmHops = 47;     // Fix Round 4 SS1: gain-smoothing confirmation (~251 ms, the readout's proven count)
    static constexpr int   kSmKernelBins  = 8;      // Fix Round 4 SS1: neighbourhood half-width (+-8 bins = 17-bin log-mean)
    static constexpr float kSmTripDb      = 6.0f;   // Fix Round 4 SS1: instant-kill rise above the pause's leaky level
    static constexpr float kSmFallPerHop  = 0.34f;  // Fix Round 4 SS1: amount fall per hop when not killed outright
    // Fix Round 2 Item 4: readout pause line, re-based -30 -> -34 dBFS with
    // a 250 ms continuous-pause confirmation (see the readout block below).
    static constexpr float kReadoutPauseLineDb = -34.0f;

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
        hum.prepare (newSampleRate);
        hum.setMode (humMode);
        reset();
        hum.reset(); hum.setMode (humMode);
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
        hfFloor = 0.0f;
        hum.reset();
        smoothGain.fill (1.0f);
        guardHang.fill (0);
        cohPrev.fill (0);            // ReSpec Item 1: previous hop's coherence flags
        nrSmoothDb = 0.0f;           // ReSpec Item 6: live NR readout smoother
        nrReadoutAtomic.store (0.0f, std::memory_order_relaxed);
        rdAvgIn.fill (0.0f);         // Fix Round 2 Item 4: readout per-bin averages
        rdAvgOut.fill (0.0f);
        noiseFloorBuf[0].fill (-100.0f); noiseFloorBuf[1].fill (-100.0f);   // Live Analyzer Rev 2 snapshot
        noiseFloorPublished.store (0, std::memory_order_relaxed);
        noiseFloorValid.store (false, std::memory_order_relaxed);
        rdSeeded = false;
        rdPauseHops = 0;
        psHops = 0;                  // Fix Round 3 SS3.1/SS4.1 state
        psFloorDb = 0.0f;
        deepAmt = 0.0f;
        tonAmt = 0.0f;
        tonAvg.fill (0.0f);
        tonSeeded = false;
        tonMult.fill (1.0f);
        smHops = 0; smAmt = 0.0f; smLevelDb = 0.0f; smHopLevelDb = 0.0f;
        lastFrameDb = -140.0f;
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

    // ReSpec Item 6: live NR readout (pause-frame mean applied reduction, dB,
    // held while voice is active). Read-only copy of a DSP value; paint-only.
    float getNrReductionDb() const { return nrReadoutAtomic.load (std::memory_order_relaxed); }

    // Live Analyzer Rev 2 (Dec 8, Sonny's direction): per-bin RESIDUAL
    // NOISE FLOOR snapshot, in dBFS -- where the room noise sits after the
    // NR has done its work, per frequency. Derived from rdAvgOut, the same
    // output-side EMA the numeric readout above is built from (the readout
    // is the mean of 20*log10(rdAvgIn/rdAvgOut); this line is rdAvgOut
    // itself, converted with the same magnitude convention the spectrum
    // analyzer uses, mag * 4 / fftSize, so the white line and the voice
    // spectrum share one honest dBFS scale). At Att 0, rdAvgOut == rdAvgIn
    // and the line shows the room noise at its natural level; as reduction
    // deepens the line sinks by exactly the reduction. Published
    // double-buffered from the readout block; the editor reads a complete
    // curve or none. Returns false until the first confirmed pause has
    // seeded a measurement. Read-only w.r.t. the DSP path.
    bool getNoiseFloorDb (std::array<float, numBins>& out) const
    {
        if (! noiseFloorValid.load (std::memory_order_relaxed)) return false;
        out = noiseFloorBuf[(size_t) noiseFloorPublished.load (std::memory_order_relaxed)];
        return true;
    }

    void setHumMode (int m) { humMode = m; hum.setMode (m); }
    int getHumMode() const { return humMode; }
    int getDetectedHum() const { return hum.getDetectedFundamental(); }
    HumRemover& getHum() { return hum; }

    float processSample (float inputIn)
    {
        float input = hum.processSample (inputIn);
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
        // ReSpec Item 6.2(1): frame level for the readout's pause-range test.
        lastFrameDb = 20.0f * std::log10 (std::max (frameRms, 1.0e-7f));
        { double hs = 0.0; for (int i = fftSize - hopSize; i < fftSize; ++i) hs += (double) history[(size_t) i] * (double) history[(size_t) i];
          lastHopDb = 20.0f * std::log10 (std::max ((float) std::sqrt (hs / (double) hopSize), 1.0e-7f)); }

        updateNoiseEstimate (mag, frameAudible);
        if (frameAudible)
        {
            updateBroadbandFloor (mag);
            updateHFFloor (mag);
        }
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

    void updateHFFloor (const std::array<float, numBins>& mag)
    {
        int startBin = (int) std::ceil (6000.0 * fftSize / sampleRate);
        if (startBin >= numBins - 10) return;
        std::array<float, numBins> tmp {}; int cnt=0;
        for (int b=startBin;b<numBins;++b) tmp[(size_t)cnt++]=mag[(size_t)b];
        int k=cnt/5; std::nth_element(tmp.begin(), tmp.begin()+k, tmp.begin()+cnt); float p=tmp[(size_t)k];
        if (hfFloor==0.0f){ hfFloor=p; return; }
        float rate=(p<hfFloor)?0.10f:0.002f; hfFloor += rate*(p-hfFloor);
    }
    float hissWeight (int bin) const
    {
        float freq=(float)bin*(float)sampleRate/(float)fftSize;
        if(freq<3000.0f) return 0.0f; if(freq>=6000.0f) return 1.0f;
        return juce::jlimit(0.0f,1.0f, std::log2(freq/3000.0f)); // 1-octave ramp 3-6k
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
        // Fix Round 3 SS3.1: frame-level pause state, shared by SS3 (deepening)
        // and SS4 (tonality) -- built once, here, at the top of applyGains()
        // where lastFrameDb for this frame is already set by processFrame().
        // Independent of the readout's rdPauseHops state: nothing is shared.
        if (lastFrameDb < kPauseLineDb) ++psHops; else psHops = 0;
        if (psHops == 1) psFloorDb = lastFrameDb;
        else if (psHops > 1) psFloorDb = std::min (psFloorDb, lastFrameDb);
        // SS3.2 onset release: once confirmed, a frame that rises >= 6 dB
        // above the streak's floor ends the streak immediately.
        if (psHops > kTonConfirmHops && lastFrameDb > psFloorDb + 6.0f) psHops = 0;
        const float deepTarget = (psHops >= kDeepConfirmHops) ? 1.0f : 0.0f;
        deepAmt += juce::jlimit (-0.10f, 1.0f / 19.0f, deepTarget - deepAmt);
        const float tonTarget = (psHops >= kTonConfirmHops) ? 1.0f : 0.0f;
        tonAmt += juce::jlimit (-0.10f, 1.0f / 19.0f, tonTarget - tonAmt);
        if (lastFrameDb < kPauseLineDb) ++smHops; else smHops = 0;
        if (smHops == 1) smLevelDb = lastFrameDb;
        else if (smHops > 1) smLevelDb += (1.0f - std::exp (-(float) hopSize / (0.250f * (float) sampleRate))) * (lastFrameDb - smLevelDb);
        if (smHops == 1) smHopLevelDb = lastHopDb;
        else if (smHops > 1) smHopLevelDb += (1.0f - std::exp (-(float) hopSize / (0.250f * (float) sampleRate))) * (lastHopDb - smHopLevelDb);
        // Instant kill: streak broken, or content arriving inside the pause
        // (frame OR newest hop risen >= kSmTripDb above the pause's leaky level).
        if (smHops == 0 || (smHops > kSmConfirmHops && (lastFrameDb > smLevelDb + kSmTripDb || lastHopDb > smHopLevelDb + kSmTripDb))) smAmt = 0.0f;
        else
        {
            const float smTarget = (smHops >= kSmConfirmHops) ? 1.0f : 0.0f;
            smAmt += juce::jlimit (-kSmFallPerHop, 1.0f / 19.0f, smTarget - smAmt);
        }
        dbgPsHops = psHops; dbgDeepAmt = deepAmt; dbgTonAmt = tonAmt;
        std::array<float, numBins> gain;
        std::array<float, numBins> relArr {}; relArr.fill(0.08f);
        // Fix pass (Duke Fix Brief Items 1/2/7): per-bin guard / noise-domination flags
        // ReSpec Item 1.2: the per-bin flag is now the RAW guard (guardRaw) --
        // it no longer opens the sibilance lane directly; see the coherence
        // gate below. ReSpec Item 3.1: per-bin protection weights are stored
        // (vwFloorArr / vwHArr) for the widened selection test.
        std::array<char, numBins> guardRaw {}; guardRaw.fill(0);
        std::array<char, numBins> cohArr {}; cohArr.fill(0);
        std::array<char, numBins> laneArr {}; laneArr.fill(0);
        std::array<char, numBins> noiseDomArr {}; noiseDomArr.fill(0);
        std::array<char, numBins> pauseBinArr {}; pauseBinArr.fill(0);   // Fix Round 2 Item 1.2
        std::array<float, numBins> vwFloorArr {}; vwFloorArr.fill(0.0f);
        std::array<float, numBins> vwHArr {}; vwHArr.fill(0.0f);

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

        // §4.4 harmonic preservation: find f0 peak 80-400Hz
        std::array<float, numBins> harmBoost {}; harmBoost.fill(0.0f);
        {
            int loB=(int)std::ceil(80.0*fftSize/sampleRate), hiB=(int)std::floor(400.0*fftSize/sampleRate);
            int best=-1; float bestMag=0; for(int b=loB;b<=hiB&&b<numBins;++b){ if(mag[(size_t)b]>bestMag){bestMag=mag[(size_t)b]; best=b;} }
            if(best>0){ float bn=noiseEst[(size_t)best]*bias; float snr=(bn>1e-9f)?bestMag/bn:0; if(snr>8.0f){ float f0freq=(float)best*(float)sampleRate/(float)fftSize; for(float mult=1; mult*f0freq<=4000.0f; ++mult){ int cb=(int)std::round(mult*(float)best); for(int d=-1;d<=1;++d){ int idx=cb+d; if(idx>=0&&idx<numBins) harmBoost[(size_t)idx]=std::max(harmBoost[(size_t)idx],0.5f); } } } }
        }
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
            // §4.1/4.2 voice weights
            auto rampLog=[&](float snr,float lo,float hi){ if(snr<=lo) return 0.0f; if(snr>=hi) return 1.0f; return (std::log(snr)-std::log(lo))/(std::log(hi)-std::log(lo)); };
            float vwFloor = rampLog(snrBin,1.0f,8.0f);
            float vwOver  = rampLog(snrBin,3.0f,8.0f);
            vwFloor = std::max(vwFloor, harmBoost[(size_t)b]); vwOver = std::max(vwOver, harmBoost[(size_t)b]);
            // Fix Round 3 SS3.3: ambiguous-bin deepening. dAmt is nonzero only
            // when the whole frame is a confirmed pause (deepAmt > 0), this
            // bin is ambiguous (snrBin in [kAmbSnrLo, kAmbSnrHi]) and it
            // carries no harmonic protection. The deepened weights are LOCAL:
            // vwFloorArr / vwHArr, the selection test, pauseBinArr, the raw
            // guard, the coherence gate, the lane, relArr and the readout all
            // keep reading the TRUE weights.
            const float ambBin = (snrBin >= kAmbSnrLo && snrBin <= kAmbSnrHi
                                  && harmBoost[(size_t)b] == 0.0f) ? 1.0f : 0.0f;
            const float dAmt = deepAmt * ambBin;
            const float vwFloorD = vwFloor * (1.0f - kDeepScale * dAmt);
            const float vwOverD  = vwOver  * (1.0f - kDeepScale * dAmt);
            dbgSnr[(size_t)b] = snrBin; dbgDAmt[(size_t)b] = dAmt;
            auto effFloor=[&](float floorDb){ float db = floorDb + vwFloorD*(-18.0f - floorDb); return std::pow(10.0f, db/20.0f); };
            // Fix Round 2 Item 1.2 Step 1: the path-H voice weight is hoisted
            // ABOVE the path-A/B protect() calls (mechanical reorder -- the
            // same expressions, the same inputs, evaluated earlier; where
            // hw == 0 or attenuation == 0, vwH = 0). floorHdb / floorH /
            // overH / gH are still computed inside the hw > 0 block below,
            // using this hoisted vwH.
            const float hw = hissWeight(b);
            float nH = 0.0f;
            float vwH = 0.0f;
            if (hw > 0.0f && attenuation > 0.0f)
            {
                float wFloorH = 1.0f/(1.0f+std::pow(snrBin/4.0f,2.0f));
                // Fix Item 2b: HF floor-term weight grows with Attenuation (0.85 + 0.15*Att^2)
                nH = std::max(n, wFloorH*(0.85f + 0.15f*attenuation*attenuation)*hfFloor*bias);
                vwH = rampLog( (nH>1e-9f? m/nH:999.0f), 3.0f, 8.0f); vwH=std::max(vwH,harmBoost[(size_t)b]);
            }
            // Fix Round 2 Item 1.2 Step 2: the pause-bin flag. A bin is a
            // pause bin iff ALL THREE hold: vwFloor < 0.25, vwH < 0.25,
            // harmBoost == 0. (Independent of the Item 2 selection test:
            // pauseBinArr keeps its own 0.25 thresholds -- do not unify.)
            const bool pauseBin = (vwFloor < 0.25f && vwH < 0.25f && harmBoost[(size_t)b] == 0.0f);
            pauseBinArr[(size_t)b] = pauseBin ? 1 : 0;
            // Fix Round 2 Item 1.2 Step 3: pause-aware protection. protect()
            // itself is NOT edited; for a pause bin there is no voice in the
            // bin for it to protect, so the gain passes through unchanged.
            // Fix Round 3 SS3.3: protect() itself is NOT edited. A scaled
            // sibling is used ONLY where dAmt > 0; pause bins keep the
            // round-2 behaviour and every other bin calls protect() as shipped.
            auto protectScaled = [&] (float g, float n, float scale)
            {
                if (n <= 1.0e-9f) return g;
                float snr = m / n;
                float p = juce::jlimit (0.0f, 1.0f,
                                        (std::log (snr) - std::log (3.0f))
                                            / (std::log (8.0f) - std::log (3.0f)));
                float out = g + (1.0f - g) * p * 0.60f * scale;
                if (snr > 16.0f) out = out + (1.0f - out) * 0.6f * scale;
                return out;
            };
            auto protectFor = [&] (float gg, float nn) {
                if (pauseBin) return gg;
                if (dAmt > 0.0f) return protectScaled (gg, nn, 1.0f - kDeepScale * dAmt);
                return protect (gg, nn);
            };
            float overAeff = overA*(1.0f-vwOverD)+1.0f*vwOverD;
            float floorAdb = -36.0f - 5.0f*(1.0f-vwFloorD); // noise-dominated bins (vw=0) get a -41 dB floor: deeper inter-harmonic reduction; voice-owned bins keep -36 -> -18 protection
            float gA = protectFor (subGain (overAeff, std::pow(10.0f,(floorAdb + vwFloorD*(-18.0f-floorAdb))/20.0f), nA), nA);
            float g = std::pow (juce::jlimit (0.0f, 1.0f, gA), attenuation);

            if (bw > 0.0f && ambExp > 0.0f)
            {
                float overBeff = overB*(1.0f-vwOverD)+1.0f*vwOverD;
                float gB = protectFor (subGain (overBeff, effFloor(-40.0f), n), n);
                float gBand = 1.0f - bw * (1.0f - juce::jlimit (0.0f, 1.0f, gB));
                g *= std::pow (gBand, ambExp);
            }
            // §2 Path H (hiss)
            float vwHbin = vwH; // path H's own voice weight, hoisted above (0 where path H is not in play)
            if (hw>0.0f && attenuation>0.0f)
            {
                // sibilance guard: voice-active collapses floor toward -18 (via vwH) and over toward broadband
                // Fix Item 2a: floor interpolated SOLELY by vwH (path H's own SNR) --
                // the old vwFloor-based first computation (broadband SNR) is deleted.
                // ReSpec Item 1.3: steeper Att^2 top-of-knob depth laws, same
                // functional form. A_H / B_H calibrated on the lane-off bench
                // to lane-off >=20 dB @ Att70 / >=26 dB @ Att100 (see build notes).
                // Fix Round 2 Item 1.2 Step 4: for PAUSE BINS ONLY the vwH
                // interpolation is opened (vwHeff = 0), so a pause bin gets
                // the full floorH0 / overH0 depth uninterpolated. Every
                // non-pause bin uses vwHeff == vwH, identical to shipped.
                // vwHbin, the raw-guard test and the coherence gate below all
                // keep using the TRUE vwH, never vwHeff.
                // Fix Round 3 SS3.3 point 4: the round-2 pause-bin opening
                // (vwHeff = 0 for pause bins) extended by the same deepening
                // scale for ambiguous bins in a confirmed pause frame.
                float vwHeff   = pauseBin ? 0.0f : vwH * (1.0f - kDeepScale * dAmt);
                float floorH0 = -48.0f - kBH*attenuation*attenuation;
                float floorHdb = floorH0 + vwHeff*(-18.0f - floorH0);         // §4.1 voice floor -18 at vwH=1
                float floorH = std::pow(10.0f, floorHdb/20.0f);
                float overH0 = 5.0f + kAH*attenuation*attenuation;
                float overH = overH0*(1.0f-vwHeff)+1.0f*vwHeff;
                float gH = protectFor(subGain(overH, floorH, nH), nH);
                g *= std::pow(juce::jlimit(0.0f,1.0f,gH), attenuation*hw);
                // Fix Item 1a test, ReSpec Item 1.2: this is now the RAW guard
                // flag (>=5 kHz, path H in play, vwH>=0.25 or harmBoost>=0.5).
                // It no longer opens the lane by itself -- see coherence gate.
                float freqBin = (float)b*(float)sampleRate/(float)fftSize;
                if (freqBin >= 5000.0f && (vwH >= 0.25f || harmBoost[(size_t)b] >= 0.5f))
                    guardRaw[(size_t)b] = 1;
            }
            // ReSpec Item 3.1: store the per-bin protection weights, and set
            // the selection flag by the protection-weight test.
            // Selection test (form unchanged since the re-spec build):
            // vwFloor < kSelectThresh AND vwH < kSelectThresh AND
            // harmBoost == 0 -- bins are selected for the 7b/7c tightenings
            // where they are not voice-owned and carry no harmonic
            // protection. Fix Round 3 Step Zero reverted kSelectThresh to
            // 0.25 (see the constant). (Independent of the Item 1
            // pauseBinArr test, which keeps its own 0.25 thresholds.)
            vwFloorArr[(size_t)b] = vwFloor;
            vwHArr[(size_t)b] = vwHbin;
            noiseDomArr[(size_t)b] = (vwFloorArr[(size_t)b] < kSelectThresh && vwHArr[(size_t)b] < kSelectThresh
                                      && harmBoost[(size_t)b] == 0.0f) ? 1 : 0;
            gain[(size_t) b] = juce::jlimit (0.0f, 1.0f, g);
            relArr[(size_t) b] = (vwFloor>0.85f) ? 0.08f : 0.05f; // voice-owned bins recover fast (criterion 3), noise-dominated bins release slowly (criterion 2)
        }

        // ReSpec Item 1.2: coherence gate. A bin is coherence-active this hop
        // if its raw guard is set AND (a local rule) a majority of the raw
        // guard in its clipped +-2-bin neighbourhood is set, OR (a frame
        // rule) the frame's raw-guard count over the sibilance core band
        // (bins 107..256, 150 bins) is >= K=60. The lane opens only where
        // coherence is SUSTAINED 2 hops (cohArr && cohPrev).
        {
            int frameRaw = 0;
            for (int b = kCoreLo; b <= kCoreHi; ++b) frameRaw += guardRaw[(size_t) b] ? 1 : 0;
            const bool frameRule = frameRaw >= kFrameK;
            int cohCount = 0, laneCount = 0;
            for (int b = 0; b < numBins; ++b)
            {
                if (! guardRaw[(size_t) b]) continue;
                bool coh = frameRule;
                if (! coh)
                {
                    int lo = std::max (0, b - 2), hi = std::min (numBins - 1, b + 2);
                    int avail = hi - lo + 1, cnt = 0;
                    for (int j = lo; j <= hi; ++j) cnt += guardRaw[(size_t) j] ? 1 : 0;
                    coh = cnt >= (avail / 2 + 1);
                }
                if (coh)
                {
                    cohArr[(size_t) b] = 1;
                    if (b >= kCoreLo && b <= kCoreHi) ++cohCount;
                    if (cohPrev[(size_t) b])
                    {
                        laneArr[(size_t) b] = 1;
                        if (b >= kCoreLo && b <= kCoreHi) ++laneCount;
                    }
                }
            }
            // Instrumentation for the build notes (core-band counts this hop).
            dbgGuardRawCore = frameRaw; dbgCohCore = cohCount; dbgLaneCore = laneCount;
            dbgVwFloor = vwFloorArr; dbgVwH = vwHArr; dbgLane = laneArr;
            dbgPauseBin = pauseBinArr; dbgNoiseDom = noiseDomArr;   // Fix Round 2 Items 1/2 instrumentation
        }

        // Smooth across frequency (3-bin average) to fight musical noise.
        std::array<float, numBins> sm;
        for (int b = 0; b < numBins; ++b)
        {
            float a = gain[(size_t) std::max (0, b - 1)];
            float c = gain[(size_t) std::min (numBins - 1, b + 1)];
            sm[(size_t) b] = (a + 2.0f * gain[(size_t) b] + c) * 0.25f;
        }

        // Fix Item 1b, ReSpec Item 1.2 re-keyed: frequency smoothing may not
        // drag a LANE-active bin's target more than the 0.90 factor below its
        // own unsmoothed target. Raw-guard-but-not-lane bins keep the plain
        // 3-bin smoothed target.
        for (int b = 0; b < numBins; ++b)
            if (laneArr[(size_t) b])
                sm[(size_t) b] = std::max (sm[(size_t) b], 0.90f * gain[(size_t) b]);

        // Fix Item 7b: second 3-bin pass (effective 5-bin footprint) for bins
        // selected by the ReSpec Item 3 protection-weight test; lane-active
        // bins are exempt (ReSpec Item 1.2 re-keying).
        std::array<float, numBins> sm2 = sm;
        for (int b = 0; b < numBins; ++b)
        {
            if (noiseDomArr[(size_t) b] && ! laneArr[(size_t) b])
            {
                float a = sm[(size_t) std::max (0, b - 1)];
                float c = sm[(size_t) std::min (numBins - 1, b + 1)];
                sm2[(size_t) b] = (a + 2.0f * sm[(size_t) b] + c) * 0.25f;
            }
        }

        // Fix Round 3 SS4.2: tonality / persistent-peak suppression. In a
        // confirmed pause frame, each bin's estimated output magnitude
        // (mag * sm2 -- downstream of SS3's deepening and both frequency
        // smoothings) is tracked with a 250 ms EMA and compared with its
        // local spectral neighbourhood (median over +-25 bins excluding
        // +-3, the governing bench method's geometry). A persistently
        // prominent bin's target gain is pulled down by its measured
        // excess (2 dB floor, 8 dB cap), scaled by tonAmt.
        tonMult.fill (1.0f);
        dbgTonProm.fill (0.0f);
        if (psHops == 0) tonSeeded = false;
        if (tonAmt > 0.0f && psHops >= kTonConfirmHops)
        {
            const float aTon = 1.0f - std::exp (-(float) hopSize / (kTonTauSec * (float) sampleRate));
            if (! tonSeeded)
            {
                for (int b = 0; b < numBins; ++b) tonAvg[(size_t) b] = mag[(size_t) b] * sm2[(size_t) b];
                tonSeeded = true;
            }
            else
            {
                for (int b = 0; b < numBins; ++b)
                    tonAvg[(size_t) b] += aTon * (mag[(size_t) b] * sm2[(size_t) b] - tonAvg[(size_t) b]);
            }
            std::array<float, 44> neigh {};
            for (int b = 0; b < numBins; ++b)
            {
                if (harmBoost[(size_t) b] != 0.0f || laneArr[(size_t) b]) continue;
                int cnt = 0;
                for (int j = std::max (0, b - 25); j <= std::min (numBins - 1, b + 25); ++j)
                    if (std::abs (j - b) > 3) neigh[(size_t) cnt++] = tonAvg[(size_t) j];
                if (cnt < 8) continue;
                std::nth_element (neigh.begin(), neigh.begin() + cnt / 2, neigh.begin() + cnt);
                float med = neigh[(size_t) (cnt / 2)];
                float promDb = 20.0f * std::log10 (std::max (tonAvg[(size_t) b], 1.0e-9f)
                                                   / std::max (med, 1.0e-9f));
                dbgTonProm[(size_t) b] = promDb;
                float excess = juce::jlimit (0.0f, kTonCapDb, promDb - kTonFloorDb);
                if (excess > 0.0f)
                    tonMult[(size_t) b] = std::pow (10.0f, -excess * tonAmt / 20.0f);
            }
        }
        dbgTonMult = tonMult;

        // Smooth across time: quicker to reduce, slower to open back up.
        for (int b = 0; b < numBins; ++b)
        {
            float prev = smoothGain[(size_t) b];
            float target = sm2[(size_t) b] * tonMult[(size_t) b];   // Fix Round 3 SS4.2 step 4
            float freqB=(float)b*(float)sampleRate/(float)fftSize;
            float relCoeff = (freqB>=3000.0f && freqB<6000.0f) ? 0.08f : (freqB>=6000.0f ? 0.05f : relArr[(size_t)b]); // regression-adjusted: 0.05 below 3kHz broke Duke criterion 3 (see build note); 0.05 retained for H-band bins
            // Fix Item 1a lane, ReSpec Item 1.2 re-keyed: coherence-gated
            // fast-release lane (0.55/hop, release branch only) with a 1-hop
            // hangover keyed to the LANE (not the raw guard). Lane bins only
            // -- the global HF release coefficients above are NOT raised
            // (brief prohibition).
            bool laneActive = laneArr[(size_t) b] != 0;
            bool fastLane = laneActive || guardHang[(size_t) b] > 0;
            if (laneActive) guardHang[(size_t) b] = 1;
            else if (guardHang[(size_t) b] > 0) guardHang[(size_t) b] = 0;
            if (fastLane && target > prev) relCoeff = 0.55f;
            float coeff = (target < prev) ? 0.40f : relCoeff;
            float g = prev + coeff * (target - prev);
            // Fix Item 7c: pause steadiness -- noise-dominated bin whose target
            // is within 1 dB of the previous applied gain blends 50/50 with it.
            if (noiseDomArr[(size_t) b] && prev > 1.0e-6f && target > 1.0e-6f
                && std::abs (20.0f * std::log10 (target / prev)) <= 1.0f)
                g = 0.5f * g + 0.5f * prev;
            // §4.5 gain-rate limiter: max 6 dB per hop
            { float maxUp=prev*1.995f, maxDown=prev*0.501f; if(prev>1e-6f) g=juce::jlimit(maxDown,maxUp,g); }
            smoothGain[(size_t) b] = g;
            lastGain[(size_t) b] = g;
        }

        // Fix Round 4 SS1: pause-only applied-gain frequency smoothing (log domain).
        if (smAmt > 0.0f)
        {
            std::array<float, numBins> gs;
            for (int b = 0; b < numBins; ++b)
            {
                float acc = 0.0f; int cnt = 0;
                for (int j = std::max (0, b - kSmKernelBins); j <= std::min (numBins - 1, b + kSmKernelBins); ++j)
                    { acc += std::log (std::max (lastGain[(size_t) j], 1.0e-6f)); ++cnt; }
                float meanLog = acc / (float) cnt;
                float lg = std::log (std::max (lastGain[(size_t) b], 1.0e-6f));
                // Exemptions -- SS4.3's own gates, reused: harmonic-protected bins
                // and lane-active bins are never smoothed.
                float w = (harmBoost[(size_t) b] != 0.0f || laneArr[(size_t) b]) ? 0.0f : smAmt;
                gs[(size_t) b] = std::exp (lg + w * (meanLog - lg));
            }
            for (int b = 0; b < numBins; ++b)
                { lastGain[(size_t) b] = gs[(size_t) b]; smoothGain[(size_t) b] = gs[(size_t) b]; }
        }
        for (int b = 0; b < numBins; ++b)
        {
            fftOut[(size_t) b] *= lastGain[(size_t) b];
            // Keep the negative-frequency half a true conjugate mirror, or
            // the inverse transform's real part is wrong.
            if (b > 0 && b < fftSize / 2)
                fftOut[(size_t) (fftSize - b)] = std::conj (fftOut[(size_t) b]);
        }

        // ReSpec Item 1.2: coherence history for next hop's sustain test.
        cohPrev = cohArr;

        // Fix Round 2 Item 4: live NR readout, REDEFINED. The readout now
        // reports the per-bin time-averaged magnitude ratio over pause
        // frames -- the same quantity verification measures (ratio of
        // averaged spectra, equal-weight mean over all 513 bins):
        //   readout = (1/513) * sum_b 20*log10 ( rdAvgIn[b] / rdAvgOut[b] )
        // where rdAvgIn / rdAvgOut are 250 ms EMAs, over confirmed
        // pause-range frames only, of mag[b] and mag[b]*smoothGain[b].
        // The old per-frame dB-mean definition is superseded in full.
        // Pause-range: lastFrameDb < kReadoutPauseLineDb (-34 dBFS,
        // re-based for this vocal), CONFIRMED by 47 consecutive
        // pause-range hops (~251 ms) before anything updates. On
        // non-pause / unconfirmed frames nothing updates -- the reading
        // holds, like a GR meter. At Att 0 the value fed to the smoother
        // is exactly 0.0 by definition (no NR reduction is applied at
        // Att 0). This path reads mag / smoothGain only and writes only
        // its own state; it never modifies any gain or DSP state.
        if (lastFrameDb < kReadoutPauseLineDb)
            ++rdPauseHops;
        else
            rdPauseHops = 0;
        if (lastFrameDb < kReadoutPauseLineDb && rdPauseHops >= 47)
        {
            const float alpha = 1.0f - std::exp (-(float) hopSize / (0.250f * (float) sampleRate)); // tau 250 ms
            if (! rdSeeded)
            {
                for (int b = 0; b < numBins; ++b)
                {
                    rdAvgIn [(size_t) b] = mag[(size_t) b];
                    rdAvgOut[(size_t) b] = mag[(size_t) b] * smoothGain[(size_t) b];
                }
                rdSeeded = true;
            }
            else
            {
                for (int b = 0; b < numBins; ++b)
                {
                    rdAvgIn [(size_t) b] += alpha * (mag[(size_t) b] - rdAvgIn [(size_t) b]);
                    rdAvgOut[(size_t) b] += alpha * (mag[(size_t) b] * smoothGain[(size_t) b] - rdAvgOut[(size_t) b]);
                }
            }
            float meanDb = 0.0f;
            for (int b = 0; b < numBins; ++b)
                meanDb += 20.0f * std::log10 (std::max (rdAvgIn[(size_t) b], 1.0e-9f)
                                              / std::max (rdAvgOut[(size_t) b], 1.0e-9f));
            meanDb /= (float) numBins;
            if (attenuation == 0.0f) meanDb = 0.0f;   // zero at Att 0, by definition
            // Live Analyzer Rev 2 (Dec 8): publish the residual noise
            // floor (rdAvgOut in dBFS) alongside this readout -- same EMAs,
            // same hop, no second measurement. Display path only; writes
            // only its own snapshot buffers.
            {
                const int back = 1 - noiseFloorPublished.load (std::memory_order_relaxed);
                for (int b = 0; b < numBins; ++b)
                {
                    float dbfs = 20.0f * std::log10 (std::max (rdAvgOut[(size_t) b], 1.0e-9f)
                                                     * (4.0f / (float) fftSize));
                    noiseFloorBuf[(size_t) back][(size_t) b] = juce::jlimit (-100.0f, 0.0f, dbfs);
                }
                noiseFloorPublished.store (back, std::memory_order_relaxed);
                noiseFloorValid.store (true, std::memory_order_relaxed);
            }
            float tauMs = (meanDb > nrSmoothDb) ? 50.0f : 300.0f;
            float coeff = 1.0f - std::exp (-(float) hopSize / (tauMs * 0.001f * (float) sampleRate));
            nrSmoothDb += coeff * (meanDb - nrSmoothDb);
            nrReadoutAtomic.store (nrSmoothDb, std::memory_order_relaxed);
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
    float hfFloor = 0.0f;
    HumRemover hum;
    int humMode = 0; // NoiseReducer default Off (preserves v1.0.1 harness unity); processor sets Auto from APVTS default
    std::array<float, numBins> smoothGain {};
    std::array<int, numBins> guardHang {};   // Fix Item 1a: 1-hop hangover flags (ReSpec: keyed to the lane)
    std::array<char, numBins> cohPrev {};     // ReSpec Item 1.2: last hop's coherence flags
    // ReSpec Item 6: live NR readout state (read-only w.r.t. the DSP path)
    float lastFrameDb = -140.0f;
    float lastHopDb = -140.0f; // Fix Round 4 SS1: newest hop's RMS level (see processFrame)
    float nrSmoothDb = 0.0f;
    std::atomic<float> nrReadoutAtomic { 0.0f };
    // Fix Round 2 Item 4: readout per-bin time averages (readout path only)
    std::array<float, numBins> rdAvgIn {};
    std::array<float, numBins> rdAvgOut {};
    // Live Analyzer (Dec 8): double-buffered per-bin NR curve snapshot
    // (display path only; published from the readout block above)
    std::array<float, numBins> noiseFloorBuf[2] {};
    std::atomic<int>  noiseFloorPublished { 0 };
    std::atomic<bool> noiseFloorValid { false };
    bool rdSeeded = false;
    int rdPauseHops = 0;
    // Fix Round 3 SS3.1/SS4.1: frame-pause state and tonality state. These
    // keep their OWN counters, separate from the readout's state above;
    // all are cleared in reset().
    int   psHops = 0;          // consecutive pause-range hops (this mechanism's own counter)
    float psFloorDb = 0.0f;    // minimum lastFrameDb since the current streak began
    float deepAmt = 0.0f;      // SS3 deepening amount, 0..1
    float tonAmt  = 0.0f;      // SS4 tonality amount, 0..1
    std::array<float, numBins> tonAvg {};   // 250 ms EMA of estimated output magnitude, pause frames only
    bool tonSeeded = false;
    std::array<float, numBins> tonMult {};  // per-bin target multiplier, 1.0 unless SS4.2 sets it
    int   smHops = 0;          // Fix Round 4 SS1: consecutive pause-range hops (this mechanism's OWN counter -- level line only)
    float smAmt  = 0.0f;       // Fix Round 4 SS1: gain-smoothing amount, 0..1
    float smLevelDb = 0.0f;    // Fix Round 4 SS1: leaky EMA (tau 250 ms) of lastFrameDb over the current streak
    float smHopLevelDb = 0.0f; // Fix Round 4 SS1: leaky EMA (tau 250 ms) of lastHopDb over the current streak
public:
    // ReSpec Items 1.2 / 3.1 instrumentation (per-hop, for the build notes /
    // Phase 3 comparison): core-band (bins 107..256) raw-guard / coherence /
    // lane counts from the most recent frame, and that frame's per-bin
    // protection weights.
    int dbgGuardRawCore = 0, dbgCohCore = 0, dbgLaneCore = 0;
    std::array<float, numBins> dbgVwFloor {};
    std::array<float, numBins> dbgVwH {};
    std::array<char, numBins> dbgLane {};
    std::array<char, numBins> dbgPauseBin {};   // Fix Round 2 Item 1.2
    std::array<char, numBins> dbgNoiseDom {};   // Fix Round 2 Item 2
    // Fix Round 3 instrumentation (read-only, for the build notes)
    int dbgPsHops = 0; float dbgDeepAmt = 0.0f, dbgTonAmt = 0.0f;
    std::array<float, numBins> dbgSnr {};
    std::array<float, numBins> dbgDAmt {};
    std::array<float, numBins> dbgTonMult {};
    std::array<float, numBins> dbgTonProm {};
private:
    std::array<float, numBins> lastMag {};
    std::array<float, numBins> lastGain {};
    int hopPos = 0;
    long samplesIn = 0;
    long frameCount = 0;
    int settleFrames = 0;   // settle frames gathered from AUDIBLE frames only
};
