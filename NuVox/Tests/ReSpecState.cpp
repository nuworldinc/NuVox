// ReSpecState — headless state round-trip check (Gate UI item): set
// gateDepthGate (Range) non-default in Gate mode and gateDepthExp (Ratio)
// non-default in Expander mode, save state, restore into a fresh processor,
// print both values. Also prints processor latency limiter on/off.
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    NuVoxProcessor p1;
    p1.setPlayConfigDetails(2, 2, 48000.0, 512);
    auto setP = [](NuVoxProcessor& p, const char* id, float v) {
        auto* par = p.parameters.getParameter(id);
        par->setValueNotifyingHost(par->convertTo0to1(v));
    };
    auto getP = [](NuVoxProcessor& p, const char* id) {
        auto* par = p.parameters.getParameter(id);
        return par->convertFrom0to1(par->getValue());
    };
    setP(p1, "gateMode", 1.0f);            // Gate mode
    setP(p1, "gateDepthGate", 35.0f);     // Range non-default (Marcus-approved range is now 0-40)
    setP(p1, "gateMode", 0.0f);           // Expander mode
    setP(p1, "gateDepthExp", 3.10f);      // Ratio non-default
    setP(p1, "attenuation", 70.0f);
    juce::MemoryBlock mb;
    p1.getStateInformation(mb);
    NuVoxProcessor p2;
    p2.setPlayConfigDetails(2, 2, 48000.0, 512);
    p2.setStateInformation(mb.getData(), (int)mb.getSize());
    std::printf("roundtrip: gateDepthGate=%.2f (set 35.00) gateDepthExp=%.2f (set 3.10) gateMode=%.0f attenuation=%.1f\n",
                getP(p2, "gateDepthGate"), getP(p2, "gateDepthExp"), getP(p2, "gateMode"), getP(p2, "attenuation"));
    // latency: limiter on/off
    NuVoxProcessor p3;
    p3.setPlayConfigDetails(2, 2, 48000.0, 512);
    setP(p3, "limiterOn", 1.0f); p3.prepareToPlay(48000.0, 512);
    std::printf("latency limiter ON: %d\n", p3.getLatencySamples());
    NuVoxProcessor p4;
    p4.setPlayConfigDetails(2, 2, 48000.0, 512);
    setP(p4, "limiterOn", 0.0f); p4.prepareToPlay(48000.0, 512);
    std::printf("latency limiter OFF: %d\n", p4.getLatencySamples());
    bool ok = std::abs(getP(p2, "gateDepthGate") - 35.0f) < 0.05f
           && std::abs(getP(p2, "gateDepthExp") - 3.10f) < 0.02f;
    std::printf("STATE ROUND-TRIP: %s\n", ok ? "PASS" : "FAIL");
    // ReSpec Item 6 zero-return check: hiss at Att 70 (readout rises), then
    // Attenuation -> 0: readout must return to <=0.1 dB (release ~300 ms).
    {
        NuVoxProcessor p5;
        p5.setPlayConfigDetails(1, 1, 48000.0, 512);
        setP(p5, "attenuation", 70.0f); setP(p5, "ambience", 0.0f); setP(p5, "humMode", 0.0f);
        setP(p5, "gateOn", 0.0f); setP(p5, "compOn", 0.0f); setP(p5, "eqOn", 0.0f); setP(p5, "limiterOn", 0.0f);
        p5.prepareToPlay(48000.0, 512);
        juce::MidiBuffer midi; juce::Random rng(31337);
        auto feed = [&](int seconds) {
            for (int n = 0; n < seconds * 48000 / 512; ++n) {
                juce::AudioBuffer<float> b(1, 512);
                for (int i = 0; i < 512; ++i) b.setSample(0, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.0092f); // ~-36 dBFS RMS hiss
                p5.processBlock(b, midi);
            }
        };
        feed(3);
        std::printf("NR readout after 3 s hiss @ Att70: %.2f dB\n", p5.getNrReductionDb());
        setP(p5, "attenuation", 0.0f);
        feed(1);
        std::printf("NR readout 1 s after Att -> 0: %.3f dB (300 ms release tau: ~1.25 dB expected at 1 s)\n", p5.getNrReductionDb());
        feed(1);
        std::printf("NR readout 2 s after Att -> 0: %.3f dB (bar <=0.1 within the release time)\n", p5.getNrReductionDb());
        setP(p5, "attenuation", 70.0f); feed(2);
        setP(p5, "bypass", 1.0f);
        juce::AudioBuffer<float> b(1, 512); b.clear(); p5.processBlock(b, midi);
        std::printf("NR readout on bypass: %.3f dB (bar 0.0)\n", p5.getNrReductionDb());
    }
    return ok ? 0 : 1;
}
