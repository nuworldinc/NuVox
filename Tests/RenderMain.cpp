//==============================================================================
/**
    NuVoxRender — offline file renderer for before/after tests.

    Usage: NuVoxRender <in.wav> <out.wav> <attenuation 0-100> <ambience 0-100> <Noise|Room>

    Runs the real NoiseReducer DSP (one instance per channel) over a WAV
    file. The plugin's 1024-sample latency is compensated: the tail is
    flushed with silence and the output is shifted back, so the rendered
    file lines up sample-for-sample with the input and has the same length.
*/
#include <juce_core/juce_core.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_dsp/juce_dsp.h>
#include <vector>
#include "NoiseReducer.h"

int main (int argc, char* argv[])
{
    if (argc < 6)
    {
        std::printf ("usage: NuVoxRender <in.wav> <out.wav> <attenuation 0-100> <ambience 0-100> <Noise|Room>\n");
        return 2;
    }
    const juce::File inFile { juce::String (argv[1]) };
    const juce::File outFile { juce::String (argv[2]) };
    float att = juce::jlimit (0.0f, 1.0f, (float) std::atof (argv[3]) / 100.0f);
    float amb = juce::jlimit (0.0f, 1.0f, (float) std::atof (argv[4]) / 100.0f);
    bool room = juce::String (argv[5]).equalsIgnoreCase ("Room");
    int humMode = 0; if (argc>=7) { auto h=juce::String(argv[6]); humMode = h.equalsIgnoreCase("Auto")?1:(h.equalsIgnoreCase("60")?2:(h.equalsIgnoreCase("50")?3:0)); }

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (inFile));
    if (reader == nullptr)
    {
        std::printf ("ERROR: cannot read %s\n", argv[1]);
        return 1;
    }
    const int numCh = (int) reader->numChannels;
    const int len = (int) reader->lengthInSamples;
    const double sr = reader->sampleRate;
    juce::AudioBuffer<float> buf (numCh, len);
    reader->read (&buf, 0, len, 0, true, true);

    std::vector<NoiseReducer> chans ((size_t) std::max (1, numCh));
    for (auto& c : chans)
    {
        c.prepare (sr);
        c.setHumMode (humMode);
        c.setParameters (att, amb, room);
    }

    juce::AudioBuffer<float> out (numCh, len);
    const int LAT = NoiseReducer::fftSize;
    for (int ch = 0; ch < numCh; ++ch)
    {
        auto& nr = chans[(size_t) ch];
        const float* src = buf.getReadPointer (ch);
        float* dst = out.getWritePointer (ch);
        // Feed input + LAT zeros of tail flush; output sample i+LAT is the
        // processed version of input sample i.
        for (int i = 0; i < len + LAT; ++i)
        {
            float in = (i < len) ? src[i] : 0.0f;
            float o = nr.processSample (in);
            if (i >= LAT)
                dst[i - LAT] = o;
        }
    }

    outFile.deleteFile();
    auto stream = outFile.createOutputStream();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (stream.get(), sr, (unsigned int) numCh, 16, {}, 0));
    if (writer == nullptr)
    {
        std::printf ("ERROR: cannot write %s\n", argv[2]);
        return 1;
    }
    stream.release();
    writer->writeFromAudioSampleBuffer (out, 0, len);
    std::printf ("rendered %s (%d ch, %d samples @ %.0f Hz, att %.0f, amb %.0f, %s)\n",
                 argv[2], numCh, len, sr, att * 100.0f, amb * 100.0f, room ? "Room" : "Noise");
    return 0;
}
