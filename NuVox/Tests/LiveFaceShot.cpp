// LiveFaceShot -- Live Analyzer (Dec 8) face proof: runs Sonny's real test
// vocal through the real processor while the real editor is open, and
// snapshots the face at intervals so the spectrum / NR line can be seen
// LIVE and moving. Usage: NuVoxLiveFaceShot <vocal.wav> <outPrefix>
// Writes <outPrefix>-frame1.png .. frame4.png.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"

static void setP (NuVoxProcessor& processor, const char* id, float v)
{
    for (auto* rp : processor.getParameters())
    {
        auto* wid = dynamic_cast<juce::AudioProcessorParameterWithID*> (rp);
        if (wid != nullptr && wid->paramID == juce::String (id))
        {
            if (auto* fp = dynamic_cast<juce::AudioParameterFloat*> (rp)) { *fp = v; return; }
            if (auto* bp = dynamic_cast<juce::AudioParameterBool*> (rp)) { *bp = (v > 0.5f); return; }
            if (auto* cp = dynamic_cast<juce::AudioParameterChoice*> (rp)) { *cp = (int) v; return; }
        }
    }
}

static bool snap (juce::AudioProcessorEditor& editor, const juce::String& path)
{
    auto image = editor.createComponentSnapshot (editor.getLocalBounds(), false, 1.0f);
    if (image.isNull()) return false;
    juce::File out (path);
    out.getParentDirectory().createDirectory();
    out.deleteFile();
    juce::PNGImageFormat png;
    std::unique_ptr<juce::FileOutputStream> stream (out.createOutputStream());
    if (stream == nullptr || ! png.writeImageToStream (image, *stream)) return false;
    stream.reset();
    std::printf ("LiveFaceShot: wrote %s\n", path.toRawUTF8());
    return true;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 3) { std::printf ("usage: NuVoxLiveFaceShot <vocal.wav> <outPrefix>\n"); return 2; }

    juce::AudioFormatManager fm; fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (juce::File (juce::String (argv[1]))));
    if (reader == nullptr) { std::printf ("LiveFaceShot: cannot read vocal\n"); return 1; }
    const int len = (int) reader->lengthInSamples;
    juce::AudioBuffer<float> vocal (2, len);
    reader->read (&vocal, 0, len, 0, true, true);

    NuVoxProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);
    setP (processor, "attenuation", 70.0f);
    setP (processor, "eqBand1Gain", 2.0f); setP (processor, "eqBand2Gain", -1.5f);
    setP (processor, "eqBand3Gain", 2.0f); setP (processor, "eqBand4Gain", -1.5f);
    setP (processor, "eqBand5Gain", 3.0f);
    setP (processor, "compOn", 1.0f); setP (processor, "gateOn", 1.0f);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    if (editor == nullptr) { std::printf ("LiveFaceShot: no editor\n"); return 1; }
    editor->setSize (1240, 800);
    editor->resized();

    // Play the vocal through in 512-sample blocks; every ~1.2 s of audio,
    // let the editor's 24 Hz timer run (draining the analyzer tap), then
    // snapshot. Four frames across the take.
    const int blocksPerFrame = (int) (1.2 * 48000.0 / 512.0);
    int frame = 0, pos = 0;
    juce::MidiBuffer midi;
    while (pos < len && frame < 4)
    {
        for (int b = 0; b < blocksPerFrame && pos < len; ++b)
        {
            int n = std::min (512, len - pos);
            juce::AudioBuffer<float> block (2, 512);
            for (int ch = 0; ch < 2; ++ch)
                block.copyFrom (ch, 0, vocal, ch, pos, n);
            processor.processBlock (block, midi);
            pos += n;
        }
        juce::MessageManager::getInstance()->runDispatchLoopUntil (260);
        ++frame;
        if (! snap (*editor, juce::String (argv[2]) + "-frame" + juce::String (frame) + ".png"))
            return 1;
    }
    std::printf ("LiveFaceShot: done, %d frames, %.1f s of vocal processed\n", frame, pos / 48000.0);
    return 0;
}
