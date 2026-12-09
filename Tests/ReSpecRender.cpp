// ReSpecRender — Victor's Phase-2 harness renderer for the v1.1.0 RE-SPEC round.
// Usage: ReSpecRender <in.wav> <out.wav> [key=value ...] [nrpollfile=path]
// Keys = APVTS parameter IDs. Processes through the REAL NuVoxProcessor in
// 512-sample blocks, compensates reported latency (same method as DukeRender).
// If nrpollfile is given, the processor's live NR readout (ReSpec Item 6) is
// recorded after every block as "sampleIndex readoutDb" lines.
//
// v1.1.0 SECTION-BYPASS round additions (Victor, for Duke's verification
// spec SS3.1) -- all optional; with none of them present the render path is
// byte-for-byte the original loop above:
//   toggleat=<sample>:<paramID>=<value>  (repeatable) set a parameter at an
//       exact input sample mid-render: the block loop splits the block at
//       the toggle sample and applies the value before the sub-block that
//       starts there, so the toggle is sample-accurate in the render.
//   blocksize=<n>  process in n-sample blocks instead of 512 (block-size
//       independence spot-checks, Duke SS2.1).
//   --passthrough as argv[1] (then in.wav out.wav): write the input back
//       through the identical 16-bit WAV writer with NO processing -- the
//       input_16bit_reference.wav of Duke SS1.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include <map>
#include <vector>
#include <algorithm>

struct ToggleEvent { int sample; juce::String param; float value; };

int main(int argc, char* argv[])
{
    if (argc < 3) { std::printf("usage: ReSpecRender in.wav out.wav [key=value]\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    // --passthrough mode: input -> identical 16-bit writer, no processor.
    if (juce::String(argv[1]) == "--passthrough") {
        if (argc < 4) { std::printf("usage: ReSpecRender --passthrough in.wav out.wav\n"); return 2; }
        juce::AudioFormatManager fm0; fm0.registerBasicFormats();
        juce::File inF{juce::String(argv[2])}, outF{juce::String(argv[3])};
        std::unique_ptr<juce::AudioFormatReader> r(fm0.createReaderFor(inF));
        if (!r) { std::printf("ERROR cannot read %s\n", argv[2]); return 1; }
        juce::AudioBuffer<float> buf((int)r->numChannels, (int)r->lengthInSamples);
        r->read(&buf, 0, (int)r->lengthInSamples, 0, true, true);
        outF.deleteFile();
        auto stream = outF.createOutputStream();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(stream.get(), r->sampleRate, (unsigned)r->numChannels, 16, {}, 0));
        if (!w) { std::printf("ERROR cannot write\n"); return 1; }
        stream.release();
        w->writeFromAudioSampleBuffer(buf, 0, (int)r->lengthInSamples);
        std::printf("passthrough: wrote %s (%d ch, %d samples)\n", argv[3], (int)r->numChannels, (int)r->lengthInSamples);
        return 0;
    }
    juce::File inFile{juce::String(argv[1])}, outFile{juce::String(argv[2])};
    std::map<juce::String, float> kv;
    juce::String pollPath;
    std::vector<ToggleEvent> toggles;
    int blockSize = 512;
    for (int i = 3; i < argc; ++i) {
        juce::String a(argv[i]); int eq = a.indexOfChar('=');
        if (eq > 0) {
            auto k = a.substring(0, eq);
            if (k == "nrpollfile") pollPath = a.substring(eq + 1);
            else if (k == "blocksize") blockSize = std::max(1, (int)std::atoi(a.substring(eq + 1).toRawUTF8()));
            else if (k == "toggleat") {
                auto rest = a.substring(eq + 1); int colon = rest.indexOfChar(':');
                auto kvp = rest.substring(colon + 1); int eq2 = kvp.indexOfChar('=');
                toggles.push_back({ (int)std::atoi(rest.substring(0, colon).toRawUTF8()),
                                    kvp.substring(0, eq2),
                                    (float)std::atof(kvp.substring(eq2 + 1).toRawUTF8()) });
            }
            else kv[k] = (float)std::atof(a.substring(eq + 1).toRawUTF8());
        }
    }
    std::sort(toggles.begin(), toggles.end(), [](const ToggleEvent& x, const ToggleEvent& y){ return x.sample < y.sample; });
    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(inFile));
    if (!reader) { std::printf("ERROR cannot read %s\n", argv[1]); return 1; }
    const int numCh = (int)reader->numChannels, len = (int)reader->lengthInSamples;
    const double sr = reader->sampleRate;
    juce::AudioBuffer<float> inBuf(numCh, len);
    reader->read(&inBuf, 0, len, 0, true, true);

    NuVoxProcessor proc;
    proc.setPlayConfigDetails(numCh, numCh, sr, 512);
    for (auto& p : kv) {
        if (auto* par = proc.parameters.getParameter(p.first)) par->setValueNotifyingHost(par->convertTo0to1(p.second));
        else std::printf("WARN unknown param %s\n", p.first.toRawUTF8());
    }
    proc.prepareToPlay(sr, 512);
    const int lat = proc.getLatencySamples();
    std::printf("latency reported: %d\n", lat);

    juce::File pollFile; std::unique_ptr<juce::OutputStream> pollStream;
    if (pollPath.isNotEmpty()) {
        pollFile = juce::File(pollPath); pollFile.deleteFile();
        pollStream = pollFile.createOutputStream();
    }

    juce::AudioBuffer<float> outBuf(numCh, len);
    outBuf.clear();
    const int blk = blockSize;
    juce::MidiBuffer midi;
    int totalIn = len + lat + blk;
    size_t evIdx = 0;
    for (int pos = 0; pos < totalIn; ) {
        // Apply every toggle scheduled at or before this stream position
        // BEFORE the sub-block that starts here (sample-accurate toggles).
        while (evIdx < toggles.size() && toggles[evIdx].sample <= pos) {
            auto& ev = toggles[evIdx];
            if (auto* par = proc.parameters.getParameter(ev.param)) par->setValueNotifyingHost(par->convertTo0to1(ev.value));
            else std::printf("WARN unknown toggle param %s\n", ev.param.toRawUTF8());
            std::printf("toggle applied at sample %d: %s=%.3f\n", ev.sample, ev.param.toRawUTF8(), (double)ev.value);
            ++evIdx;
        }
        int chunk = blk; // full blocks exactly like the original loop (incl.
        // the final block, whose overshoot past totalIn is zero-filled by
        // the s<len check below, as in the base harness)
        if (evIdx < toggles.size() && toggles[evIdx].sample > pos && toggles[evIdx].sample < pos + chunk)
            chunk = toggles[evIdx].sample - pos; // split the block at the toggle sample
        juce::AudioBuffer<float> b(numCh, chunk); b.clear();
        for (int ch = 0; ch < numCh; ++ch)
            for (int i = 0; i < chunk; ++i) { int s = pos + i; if (s < len) b.setSample(ch, i, inBuf.getSample(ch, s)); }
        proc.processBlock(b, midi);
        if (pollStream) {
            auto line = juce::String(pos) + " " + juce::String(proc.getNrReductionDb(), 3) + "\n";
            pollStream->writeText(line, false, false, nullptr);
        }
        for (int ch = 0; ch < numCh; ++ch)
            for (int i = 0; i < chunk; ++i) { int o = pos + i - lat; if (o >= 0 && o < len) outBuf.setSample(ch, o, b.getSample(ch, i)); }
        pos += chunk;
    }
    std::printf("latency reported (end): %d\n", proc.getLatencySamples());
    std::printf("final: compGR %.2f gateGR %.2f limGR %.2f nrReadout %.2f\n",
                proc.getCompGRDb(), proc.getGateGRDb(), proc.getLimiterGRDb(), proc.getNrReductionDb());
    outFile.deleteFile();
    auto stream = outFile.createOutputStream();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(stream.get(), sr, (unsigned)numCh, 16, {}, 0));
    if (!w) { std::printf("ERROR cannot write\n"); return 1; }
    stream.release();
    w->writeFromAudioSampleBuffer(outBuf, 0, len);
    return 0;
}
