// BypassTest -- v1.1.0 SECTION BYPASS round (Victor): parameter/state
// checks for the five new per-section bypass toggles, per Duke's
// verification spec SS2.3 (latency invariance) and SS2.4 (state
// save/restore + old-state compatibility). Audio-behaviour criteria
// (SS3 click, SS4 transparency, SS5 dry, SS6.1 bit-identity) are covered
// by the ReSpecRender renders + analysis, not by this binary.
//
// Checks:
//  1. All five bypass params exist, are bools, and default to 0 (not
//     bypassed) on a fresh processor.
//  2. Round-trip: set a mixed bypass pattern, getStateInformation ->
//     setStateInformation into a fresh processor, values must match.
//  3. Old-state compatibility: a state ValueTree that contains NO bypass
//     parameters (as a pre-bypass build would save) loads with every
//     bypass still at its default 0.
//  4. Latency invariance: getLatencySamples() for all 32 bypass
//     combinations, limiter off (expect 1024) and limiter on (expect
//     1072), polled after prepare AND after processing audio with the
//     combination engaged (fades settled).
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("%s: %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}

static void setP (NuVoxProcessor& p, const char* id, float v)
{
    auto* par = p.parameters.getParameter (id);
    if (par) par->setValueNotifyingHost (par->convertTo0to1 (v));
}
static float getP (NuVoxProcessor& p, const char* id)
{
    auto* par = p.parameters.getParameter (id);
    return par ? par->convertFrom0to1 (par->getValue()) : -999.0f;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    const char* ids[5] = { "bypassNR", "bypassGate", "bypassComp", "bypassEQ", "bypassOut" };

    // 1. existence + defaults
    {
        NuVoxProcessor p;
        p.setPlayConfigDetails (2, 2, 48000.0, 512);
        for (auto* id : ids)
        {
            auto* par = p.parameters.getParameter (id);
            check (par != nullptr, juce::String ("param exists: ") + id);
            check (par != nullptr && dynamic_cast<juce::AudioParameterBool*> (par) != nullptr,
                   juce::String ("param is bool: ") + id);
            check (getP (p, id) == 0.0f, juce::String ("default not bypassed: ") + id);
        }
    }

    // 2. round-trip of a mixed pattern
    {
        NuVoxProcessor p1;
        p1.setPlayConfigDetails (2, 2, 48000.0, 512);
        setP (p1, "bypassNR", 1.0f); setP (p1, "bypassGate", 0.0f);
        setP (p1, "bypassComp", 1.0f); setP (p1, "bypassEQ", 0.0f);
        setP (p1, "bypassOut", 1.0f);
        juce::MemoryBlock mb;
        p1.getStateInformation (mb);
        NuVoxProcessor p2;
        p2.setPlayConfigDetails (2, 2, 48000.0, 512);
        p2.setStateInformation (mb.getData(), (int) mb.getSize());
        const float want[5] = { 1, 0, 1, 0, 1 };
        for (int i = 0; i < 5; ++i)
            check (getP (p2, ids[i]) == want[i],
                   juce::String ("round-trip ") + ids[i] + " == " + juce::String (want[i]));
    }

    // 3. old-state compatibility: strip the bypass entries from a saved
    // state (what a pre-bypass build's session looks like) -> all default.
    {
        NuVoxProcessor p1;
        p1.setPlayConfigDetails (2, 2, 48000.0, 512);
        for (auto* id : ids) setP (p1, id, 1.0f);
        setP (p1, "attenuation", 70.0f);
        juce::MemoryBlock mb;
        p1.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        check (xml != nullptr, "old-state: saved state parses as XML");
        if (xml != nullptr)
        {
            for (auto* id : ids)
                if (auto* child = xml->getChildByAttribute ("id", id))
                    xml->removeChildElement (child, true);
            juce::MemoryBlock oldMb;
            juce::AudioProcessor::copyXmlToBinary (*xml, oldMb);
            NuVoxProcessor p2;
            p2.setPlayConfigDetails (2, 2, 48000.0, 512);
            p2.setStateInformation (oldMb.getData(), (int) oldMb.getSize());
            for (auto* id : ids)
                check (getP (p2, id) == 0.0f,
                       juce::String ("old-state loads not-bypassed: ") + id);
            check (std::abs (getP (p2, "attenuation") - 70.0f) < 0.05f,
                   "old-state keeps attenuation 70");
        }
    }

    // 4. latency invariance across all 32 combinations
    for (int lim = 0; lim < 2; ++lim)
    {
        bool allOk = true;
        for (int mask = 0; mask < 32; ++mask)
        {
            NuVoxProcessor p;
            p.setPlayConfigDetails (2, 2, 48000.0, 512);
            setP (p, "limiterOn", lim ? 1.0f : 0.0f);
            for (int i = 0; i < 5; ++i) setP (p, ids[i], (mask & (1 << i)) ? 1.0f : 0.0f);
            p.prepareToPlay (48000.0, 512);
            const int want = lim ? 1072 : 1024;
            if (p.getLatencySamples() != want) allOk = false;
            // process 1 s of noise with the combination engaged, re-poll
            juce::MidiBuffer midi;
            juce::Random rng (1000 + mask);
            for (int blk = 0; blk < 48000 / 512; ++blk)
            {
                juce::AudioBuffer<float> b (2, 512);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < 512; ++i)
                        b.setSample (ch, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.1f);
                p.processBlock (b, midi);
            }
            if (p.getLatencySamples() != want) allOk = false;
        }
        check (allOk, juce::String ("latency invariant == ") + (lim ? "1072" : "1024")
                      + " for all 32 bypass combos, limiter " + (lim ? "ON" : "OFF"));
    }

    // 5. NR readout rule (Duke SS2.2): bypassNR -> readout 0.000;
    //    another section's bypass must NOT force it.
    {
        auto runReadout = [] (bool useBypassNR, bool useBypassComp) {
            NuVoxProcessor p;
            p.setPlayConfigDetails (1, 1, 48000.0, 512);
            setP (p, "attenuation", 70.0f); setP (p, "ambience", 0.0f); setP (p, "humMode", 0.0f);
            setP (p, "gateOn", 0.0f); setP (p, "compOn", 0.0f); setP (p, "eqOn", 0.0f); setP (p, "limiterOn", 0.0f);
            if (useBypassNR) setP (p, "bypassNR", 1.0f);
            if (useBypassComp) setP (p, "bypassComp", 1.0f);
            p.prepareToPlay (48000.0, 512);
            juce::MidiBuffer midi;
            juce::Random rng (31337);
            for (int blk = 0; blk < 3 * 48000 / 512; ++blk)
            {
                juce::AudioBuffer<float> b (1, 512);
                for (int i = 0; i < 512; ++i) b.setSample (0, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.0092f);
                p.processBlock (b, midi);
            }
            return p.getNrReductionDb();
        };
        const float active = runReadout (false, false);
        const float bNR    = runReadout (true,  false);
        const float bComp  = runReadout (false, true);
        std::printf ("NR readout: active %.3f dB, bypassNR %.3f dB, bypassComp-only %.3f dB\n",
                     (double) active, (double) bNR, (double) bComp);
        check (active > 1.0f, "NR readout rises on hiss (sanity)");
        check (bNR == 0.0f, "NR readout == 0.000 with bypassNR engaged");
        check (std::abs (bComp - active) < 0.001f, "NR readout unaffected by bypassComp");
    }

    std::printf ("BypassTest: %s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
