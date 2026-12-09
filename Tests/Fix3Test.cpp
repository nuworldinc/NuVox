// Fix3Test — Victor's harness for the v1.1.0 FIX ROUND 3.
// Modes:
//   instr <wav> <att>   Brief SS3.5 / SS4.4 instrumentation over a WAV
//                       (spec hiss bench): pause-state engagement share,
//                       ambiguous-population hop/output-energy shares, mean
//                       deepAmt over the pause's last second, tonality
//                       excess>0 shares and promDb / tonMult at bins 20, 337.
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <cmath>
#include <vector>
#include <algorithm>
#include "NoiseReducer.h"

static constexpr double SR = 48000.0;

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

    long pauseHops = 0, engagedHops = 0;
    double deepSumLastSec = 0; long deepCntLastSec = 0;
    // ambiguous population, HF 6-16 kHz (bins 128..341)
    long hfTot = 0, hfAmb = 0;
    double hfOutE = 0, hfAmbOutE = 0, hfInE = 0, hfAmbInE = 0;
    // tonality: bin-hops with excess > 0 (tonMult < 1 while tonAmt > 0)
    long exTotHF = 0, exHF = 0, exTotA = 0, exA = 0, exTotB = 0, exB = 0;
    double prom20 = 0, prom337 = 0, mult20 = 0, mult337 = 0; long tonCnt = 0;

    for (int i = 0; i < len; ++i) {
        nr.processSample(src[i]);
        if ((i + 1) % 256 != 0) continue;
        double t = (i + 1) / SR;
        if (!(t >= 7.0 && t < 9.5)) continue;
        ++pauseHops;
        if (nr.dbgPsHops >= 94) ++engagedHops;
        if (t >= 8.5) { deepSumLastSec += nr.dbgDeepAmt; ++deepCntLastSec; }
        const auto& mag = nr.getLastMagnitudes();
        const auto& gn  = nr.getLastGains();
        for (int b = 128; b <= 341; ++b) {
            ++hfTot;
            double oe = (double)mag[(size_t)b] * gn[(size_t)b]; oe *= oe;
            double ie = (double)mag[(size_t)b]; ie *= ie;
            hfOutE += oe; hfInE += ie;
            if (nr.dbgSnr[(size_t)b] >= 1.7f && nr.dbgSnr[(size_t)b] <= 5.0f) {
                ++hfAmb; hfAmbOutE += oe; hfAmbInE += ie;
            }
            if (nr.dbgTonAmt > 0.0f) {
                ++exTotHF; if (nr.dbgTonMult[(size_t)b] < 0.999f) ++exHF;
            }
        }
        if (nr.dbgTonAmt > 0.0f) {
            for (int b = 19; b <= 22; ++b) { ++exTotA; if (nr.dbgTonMult[(size_t)b] < 0.999f) ++exA; }
            for (int b = 331; b <= 352; ++b) { ++exTotB; if (nr.dbgTonMult[(size_t)b] < 0.999f) ++exB; }
            prom20 += nr.dbgTonProm[20]; prom337 += nr.dbgTonProm[337];
            mult20 += 20.0 * std::log10(std::max(nr.dbgTonMult[20], 1.0e-6f));
            mult337 += 20.0 * std::log10(std::max(nr.dbgTonMult[337], 1.0e-6f));
            ++tonCnt;
        }
    }
    std::printf("INSTR3 att=%.0f pause(7-9.5s, %ld hops): psHops>=94 share = %.1f%% | mean deepAmt last 1s = %.3f\n",
                att * 100, pauseHops, pauseHops ? 100.0 * engagedHops / pauseHops : 0,
                deepCntLastSec ? deepSumLastSec / deepCntLastSec : 0);
    std::printf("INSTR3 att=%.0f ambiguous (snrBin 1.7-5.0) HF 6-16k: hop share = %.1f%% | output-energy share = %.1f%% | input-energy share = %.1f%%\n",
                att * 100, hfTot ? 100.0 * hfAmb / hfTot : 0,
                hfOutE > 0 ? 100.0 * hfAmbOutE / hfOutE : 0, hfInE > 0 ? 100.0 * hfAmbInE / hfInE : 0);
    std::printf("INSTR3 att=%.0f tonality excess>0 bin-hop share: HF 6-16k = %.1f%% | 850-1050Hz = %.1f%% | 15.5-16.5kHz = %.1f%% (tonAmt>0 hops: %ld)\n",
                att * 100, exTotHF ? 100.0 * exHF / exTotHF : 0, exTotA ? 100.0 * exA / exTotA : 0,
                exTotB ? 100.0 * exB / exTotB : 0, tonCnt);
    if (tonCnt)
        std::printf("INSTR3 att=%.0f bin20 (937.5Hz): mean promDb = %.2f, mean tonMult = %.2f dB | bin337 (15.8kHz): mean promDb = %.2f, mean tonMult = %.2f dB\n",
                    att * 100, prom20 / tonCnt, mult20 / tonCnt, prom337 / tonCnt, mult337 / tonCnt);
    return 0;
}

// Module-level render (NoiseReducer only, hum off, ambience 0) — the same
// render lineage as Duke's DukeMod renders: output is NOT latency
// compensated (analysis slices off the 1024-sample latency).
static int modeRender(const char* inPath, float att, const char* outPath, const char* pollPath)
{
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(juce::File(inPath)));
    if (!reader) { std::printf("ERROR cannot read %s\n", inPath); return 1; }
    const int len = (int)reader->lengthInSamples;
    juce::AudioBuffer<float> buf(1, len);
    reader->read(&buf, 0, len, 0, true, false);
    NoiseReducer nr; nr.prepare(SR); nr.setHumMode(0); nr.setParameters(att, 0.0f, false);
    const float* src = buf.getReadPointer(0);
    juce::AudioBuffer<float> out(1, len);
    float* dst = out.getWritePointer(0);
    FILE* poll = pollPath ? std::fopen(pollPath, "w") : nullptr;
    for (int i = 0; i < len; ++i) {
        dst[i] = nr.processSample(src[i]);
        if (poll && (i + 1) % 512 == 0)
            std::fprintf(poll, "%d %.3f\n", i + 1, (double)nr.getNrReductionDb());
    }
    if (poll) std::fclose(poll);
    juce::File f(outPath); f.deleteFile();
    auto stream = f.createOutputStream();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(stream.get(), SR, 1, 16, {}, 0));
    if (!w) { std::printf("ERROR cannot write %s\n", outPath); return 1; }
    stream.release();
    w->writeFromAudioSampleBuffer(out, 0, len);
    std::printf("rendered %s att=%.0f\n", outPath, att * 100);
    return 0;
}

int main(int argc, char* argv[])
{
    if (argc < 2) { std::printf("usage: Fix3Test instr <wav> <att> | render <in> <att> <out> [poll]\n"); return 2; }
    juce::String mode(argv[1]);
    if (mode == "instr" && argc >= 4) return modeInstr(argv[2], (float)std::atof(argv[3]) / 100.0f);
    if (mode == "render" && argc >= 5) return modeRender(argv[2], (float)std::atof(argv[3]) / 100.0f, argv[4], argc >= 6 ? argv[5] : nullptr);
    std::printf("unknown mode\n"); return 2;
}
