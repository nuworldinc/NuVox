// StandaloneShot -- reproduces the JUCE STANDALONE app's opening path
// (Dec 9, Sonny's report: standalone shows the face with NO knobs/buttons,
// only the EQ graph). Unlike FaceShot, this harness deliberately does NOT
// call editor->resized() and does NOT set a new size after creation: the
// standalone holder sizes the window to the editor's existing size
// (1240x800, set in the editor constructor), so if the constructor's own
// setSize() fired resized() before the knobs existed and no host ever
// resizes again, the knobs never receive bounds. This harness mimics that
// exact sequence and dumps every child component's bounds as evidence.
#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc < 2) { std::printf ("usage: NuVoxStandaloneShot <output.png>\n"); return 2; }

    NuVoxProcessor processor;
    processor.setPlayConfigDetails (2, 2, 48000.0, 512);
    processor.prepareToPlay (48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    if (editor == nullptr) { std::printf ("StandaloneShot: createEditor returned null\n"); return 1; }

    // Mimic the standalone holder: place the editor at the size it already
    // has (no size change -> JUCE does not re-fire resized()).
    editor->setBounds (0, 0, editor->getWidth(), editor->getHeight());

    // Let the 24 Hz timer tick like a real opening does.
    juce::MessageManager::getInstance()->runDispatchLoopUntil (300);

    // Evidence: dump child bounds. Knob sliders/labels with 0x0 bounds are
    // the smoking gun.
    int zeroBounds = 0, total = 0;
    for (auto* child : editor->getChildren())
    {
        ++total;
        auto b = child->getBounds();
        if (b.isEmpty()) ++zeroBounds;
        std::printf ("child %-28s visible=%d bounds=%d,%d %dx%d\n",
                     child->getComponentID().isEmpty() ? typeid (*child).name() : child->getComponentID().toRawUTF8(),
                     (int) child->isVisible(), b.getX(), b.getY(), b.getWidth(), b.getHeight());
    }
    std::printf ("StandaloneShot: %d children, %d with EMPTY bounds\n", total, zeroBounds);

    auto image = editor->createComponentSnapshot (editor->getLocalBounds(), false, 1.0f);
    if (image.isNull()) { std::printf ("StandaloneShot: snapshot null\n"); return 1; }
    juce::File out = juce::File (juce::String (argv[1]));
    out.getParentDirectory().createDirectory();
    out.deleteFile();
    juce::PNGImageFormat png;
    std::unique_ptr<juce::FileOutputStream> stream (out.createOutputStream());
    if (stream == nullptr || ! png.writeImageToStream (image, *stream))
    { std::printf ("StandaloneShot: failed to write %s\n", argv[1]); return 1; }
    stream.reset();
    std::printf ("StandaloneShot: wrote %s (%d x %d)\n", argv[1], image.getWidth(), image.getHeight());
    return 0;
}
