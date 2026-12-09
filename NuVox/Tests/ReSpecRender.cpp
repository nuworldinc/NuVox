// ReSpecRender — Victor's Phase-2 harness renderer for the v1.1.0 RE-SPEC round.
// Usage: ReSpecRender <in.wav> <out.wav> [key=value ...] [nrpollfile=path]
// Keys = APVTS parameter IDs. Processes through the REAL NuVoxProcessor in
// 512-sample blocks, compensates reported latency (same method as DukeRender).
// If nrpollfile is given, the processor's live NR readout (ReSpec Item 6) is
// recorded after every block as "sampleIndex readoutDb" lines.
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include <map>

int main(int argc, char* argv[])
{
    if (argc < 3) { std::printf("usage: ReSpecRender in.wav out.wav [key=value]\n"); return 2; }
    juce::ScopedJuceInitialiser_GUI init;
    juce::File inFile{juce::String(argv[1])}, outFile{juce::String(argv[2])};
    std::map<juce::String, float> kv;
    juce::String pollPath;
    for (int i = 3; i < argc; ++i) {
        juce::String a(argv[i]); int eq = a.indexOfChar('=');
        if (eq > 0) {
            auto k = a.substring(0, eq);
            if (k == "nrpollfile") pollPath = a.substring(eq + 1);
            else kv[k] = (float)std::atof(a.substring(eq + 1).toRawUTF8());
        }
    }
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
    const int blk = 512;
    juce::MidiBuffer midi;
    int totalIn = len + lat + blk;
    for (int pos = 0; pos < totalIn; pos += blk) {
        juce::AudioBuffer<float> b(numCh, blk); b.clear();
        for (int ch = 0; ch < numCh; ++ch)
            for (int i = 0; i < blk; ++i) { int s = pos + i; if (s < len) b.setSample(ch, i, inBuf.getSample(ch, s)); }
        proc.processBlock(b, midi);
        if (pollStream) {
            auto line = juce::String(pos) + " " + juce::String(proc.getNrReductionDb(), 3) + "\n";
            pollStream->writeText(line, false, false, nullptr);
        }
        for (int ch = 0; ch < numCh; ++ch)
            for (int i = 0; i < blk; ++i) { int o = pos + i - lat; if (o >= 0 && o < len) outBuf.setSample(ch, o, b.getSample(ch, i)); }
    }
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
