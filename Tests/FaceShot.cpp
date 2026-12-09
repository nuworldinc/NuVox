// FaceShot -- v1.1.0 face-match render proof (Victor): creates the real
// NuVox editor offscreen, lets its timer tick briefly, and writes a PNG
// snapshot of the editor to the path given as argv[1].
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("usage: NuVoxFaceShot <output.png>\n"); return 2; }

    NuVoxProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    // v2 proof state: set a lively, mockup-like working state through the
    // real parameters + public meter atomics so the snapshot shows the face
    // as it looks in use (lit LED ladders, shaped EQ curve, NR readout).
    // Harness only -- no plugin behaviour changes.
    // NOTE: values must go through the parameter objects (operator= notifies
    // APVTS listeners); a raw atomic store() would leave editor attachments
    // showing defaults -- a harness artifact, not a plugin bug.
    auto setP = [&] (const char* id, float v) {
        for (auto* rp : processor.getParameters())
        {
            auto* wid = dynamic_cast<juce::AudioProcessorParameterWithID*> (rp);
            if (wid != nullptr && wid->paramID == juce::String (id)) {
                if (auto* fp = dynamic_cast<juce::AudioParameterFloat*> (rp)) { *fp = v; return; }
                if (auto* bp = dynamic_cast<juce::AudioParameterBool*> (rp)) { *bp = (v > 0.5f); return; }
                if (auto* cp = dynamic_cast<juce::AudioParameterChoice*> (rp)) { *cp = (int) v; return; }
            }
        }
    };
    setP ("eqBand1Gain", 2.0f); setP ("eqBand2Gain", -1.5f); setP ("eqBand3Gain", 2.0f);
    setP ("eqBand4Gain", -1.5f); setP ("eqBand5Gain", 3.0f);
    setP ("compMakeup", 3.5f); setP ("gateOn", 1.0f); setP ("compOn", 1.0f); setP ("gateMode", 1.0f);
    setP ("outputGain", -0.5f);
    // FIX ROUND (Dec 8): optional extra arguments argv[3..] are id=value
    // parameter overrides applied on top of the proof state above, used
    // to render one face per bypassed section (e.g. bypassNR=1). With no
    // extra arguments the harness behaves exactly as before.
    for (int a = 3; a < argc; ++a)
    {
        juce::String arg (argv[a]);
        auto eq = arg.indexOfChar ('=');
        if (eq > 0) setP (arg.substring (0, eq).toRawUTF8(), (float) arg.substring (eq + 1).getDoubleValue());
    }
    { const float g5[5] = {2.0f, -1.5f, 2.0f, -1.5f, 3.0f}; const float f5[5] = {100.0f, 300.0f, 1000.0f, 4000.0f, 10000.0f};
      for (int ch = 0; ch < 2; ++ch) { auto& eq = processor.getEQ (ch); eq.setOn (true); for (int i = 0; i < 5; ++i) eq.setBand (i, true, f5[i], g5[i], 1.0f); } }
    processor.compGR.store (9.0f); // GR is a positive magnitude in this DSP; 9 dB lights the GR ladder like the photo
    processor.meterLevel[0].store (0.74f); processor.meterLevel[1].store (0.84f); // Pass 3: demo level lights the output ladders up into the orange, as the photo shows (-2.6 / -1.5 dB)
    processor.meterPeak[0].store (0.88f);  processor.meterPeak[1].store (0.93f);
    processor.nrReductionDb.store (8.4f);
    processor.limiterGR.store (1.2f); processor.limiterPeakGR.store (1.2f);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    if (editor == nullptr) { std::printf ("FaceShot: createEditor returned null\n"); return 1; }
    editor->setSize (1240, 800);

    // Let the editor's 24 Hz timer tick a few times (NR readout, warnings,
    // gate-depth attachment) so the snapshot shows the live face.
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);
    std::printf ("FaceShot debug: outputGain=%.2f eqBand1Gain=%.2f compMakeup=%.2f gateMode=%.1f\n",
                 processor.outputGainParam ? processor.outputGainParam->load() : -999.0f,
                 processor.eqGainParam[0] ? processor.eqGainParam[0]->load() : -999.0f,
                 processor.compMakeupParam ? processor.compMakeupParam->load() : -999.0f,
                 processor.gateModeParam ? processor.gateModeParam->load() : -999.0f);
    editor->resized();
    { juce::Image warm (juce::Image::ARGB, 1, 1, true); juce::Graphics wg (warm); editor->paint (wg); } // warm paint path once

    // v3 sharpening pass: render the snapshot supersampled (argv[2] = scale,
    // default 3.0) so text, the EQ curve and every vector edge are rasterised
    // at 3x and can be downscaled cleanly for delivery.
    float scale = (argc > 2) ? (float) atof (argv[2]) : 3.0f;
    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), false, scale);
    if (image.isNull()) { std::printf ("FaceShot: snapshot image is null\n"); return 1; }

    juce::File out = juce::File (juce::String (argv[1]));
    out.getParentDirectory().createDirectory();
    out.deleteFile();
    juce::PNGImageFormat png;
    std::unique_ptr<juce::FileOutputStream> stream (out.createOutputStream());
    if (stream == nullptr || ! png.writeImageToStream (image, *stream))
    { std::printf ("FaceShot: failed to write %s\n", argv[1]); return 1; }
    stream.reset();
    std::printf ("FaceShot: wrote %s (%d x %d)\n", argv[1], image.getWidth(), image.getHeight());
    return 0;
}
