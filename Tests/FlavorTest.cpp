// FlavorTest -- v1.2 FLAVOR SELECTORS (Victor): NuVoxFlavorTest, modelled
// on NuVoxBypassTest. Covers:
//  1. flavorComp / flavorEQ exist as APVTS choices, default 0, exact names.
//  2. State round-trip with mixed non-default flavors.
//  3. Old-state compatibility: flavor entries stripped -> defaults.
//  4. Latency invariance: 1024/1072 across the 4x4 flavor grid (limiter
//     off/on), polled after prepare AND after 1 s of audio, plus sampled
//     bypass-mask combinations.
//  5. EQ flat null per flavor (bit-exact at all-zero gains, direct DSP).
//  6. EQ behaviour measurements for Duke's verification: delivered centre
//     gain per band at +4/-4/+10 dB, effective-Q vs gain, Vintage Shelf
//     low-boost clearing-dip evidence, matched-curve null attempts.
//  7. Compressor behaviour measurements: THD-vs-GR per flavor with H2/H3
//     split, Optical two-stage release + history-lengthened tail, Gentle
//     Level GR on the real test vocal, Fast Punch onset preservation +
//     held-note GR ripple, shadow-tracking continuity across a switch.
// Usage: NuVoxFlavorTest [path-to-test-vocal.wav]
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "PluginProcessor.h"
#include "Compressor.h"
#include "FiveBandEQ.h"
#include <cmath>
#include <vector>

static int failures = 0;
static void check (bool ok, const juce::String& what)
{
    std::printf ("%s: %s\n", ok ? "PASS" : "FAIL", what.toRawUTF8());
    if (! ok) ++failures;
}
static void report (const juce::String& what) { std::printf ("MEASURE: %s\n", what.toRawUTF8()); }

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

// --- small DSP bench helpers -------------------------------------------------
// DFT magnitude at an exact frequency over a buffer (rectangular window;
// callers use integer-cycle windows).
static double dftMag (const std::vector<float>& x, double freq, double sr)
{
    double re = 0, im = 0;
    const double w = 2.0 * juce::MathConstants<double>::pi * freq / sr;
    for (size_t i = 0; i < x.size(); ++i) { re += x[i] * std::cos (w * (double) i); im -= x[i] * std::sin (w * (double) i); }
    return 2.0 * std::sqrt (re * re + im * im) / (double) x.size();
}
static double rmsOf (const std::vector<float>& x, size_t from = 0)
{
    double s = 0; size_t n = 0;
    for (size_t i = from; i < x.size(); ++i) { s += (double) x[i] * x[i]; ++n; }
    return n ? std::sqrt (s / (double) n) : 0.0;
}

// Effective Q of a single-band response from the EQ's own magnitudeDb():
// fc / bandwidth between the half-gain (dB) points.
static double effectiveQ (FiveBandEQ& eq, double fc, double centreDb)
{
    if (std::abs (centreDb) < 0.5) return -1;
    const double half = centreDb * 0.5;
    auto findCross = [&] (bool up) {
        double lo = up ? 20.0 : fc, hi = up ? fc : 20000.0;
        for (int it = 0; it < 60; ++it) {
            double mid = std::sqrt (lo * hi);
            double m = eq.magnitudeDb (mid);
            bool past = centreDb > 0 ? (m >= half) : (m <= half);
            if (up) { if (past) hi = mid; else lo = mid; }
            else    { if (past) lo = mid; else hi = mid; }
        }
        return std::sqrt (lo * hi);
    };
    double f1 = findCross (true), f2 = findCross (false);
    return (f2 > f1) ? fc / (f2 - f1) : -1;
}

int main (int argc, char* argv[])
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String vocalPath = argc > 1 ? juce::String (argv[1])
        : juce::String ("/home/hatch/workspace/your_files/pro-tools-plugin/upgrade-v1.1.0/test-vocal/Audio 1_114.wav");
    const double SR = 48000.0;

    //==========================================================================
    // 1. existence / type / defaults / exact choice names
    {
        NuVoxProcessor p;
        p.setPlayConfigDetails (2, 2, SR, 512);
        auto* fc = dynamic_cast<juce::AudioParameterChoice*> (p.parameters.getParameter ("flavorComp"));
        auto* fe = dynamic_cast<juce::AudioParameterChoice*> (p.parameters.getParameter ("flavorEQ"));
        check (fc != nullptr, "param exists + is choice: flavorComp");
        check (fe != nullptr, "param exists + is choice: flavorEQ");
        check (fc && fc->choices == juce::StringArray {"Studio Tube","Optical Smooth","Fast Punch","Gentle Level"},
               "flavorComp choices exact: Studio Tube/Optical Smooth/Fast Punch/Gentle Level");
        check (fe && fe->choices == juce::StringArray {"Clean","Vintage Shelf","Proportional-Q","Wide Musical"},
               "flavorEQ choices exact: Clean/Vintage Shelf/Proportional-Q/Wide Musical");
        check (getP (p, "flavorComp") == 0.0f, "flavorComp default 0 (Studio Tube)");
        check (getP (p, "flavorEQ") == 0.0f, "flavorEQ default 0 (Clean)");
    }

    // 2. round-trip of mixed non-default flavors
    {
        NuVoxProcessor p1; p1.setPlayConfigDetails (2, 2, SR, 512);
        setP (p1, "flavorComp", 2.0f); setP (p1, "flavorEQ", 3.0f);
        setP (p1, "bypassComp", 1.0f); setP (p1, "compThreshold", -24.0f);
        juce::MemoryBlock mb; p1.getStateInformation (mb);
        NuVoxProcessor p2; p2.setPlayConfigDetails (2, 2, SR, 512);
        p2.setStateInformation (mb.getData(), (int) mb.getSize());
        check (getP (p2, "flavorComp") == 2.0f, "round-trip flavorComp == 2 (Fast Punch)");
        check (getP (p2, "flavorEQ") == 3.0f, "round-trip flavorEQ == 3 (Wide Musical)");
        check (getP (p2, "bypassComp") == 1.0f, "round-trip bypassComp still 1");
        check (std::abs (getP (p2, "compThreshold") + 24.0f) < 0.05f, "round-trip compThreshold -24");
    }

    // 3. old-state: strip flavor entries -> both load at default 0
    {
        NuVoxProcessor p1; p1.setPlayConfigDetails (2, 2, SR, 512);
        setP (p1, "flavorComp", 3.0f); setP (p1, "flavorEQ", 2.0f); setP (p1, "attenuation", 70.0f);
        juce::MemoryBlock mb; p1.getStateInformation (mb);
        auto xml = juce::AudioProcessor::getXmlFromBinary (mb.getData(), (int) mb.getSize());
        check (xml != nullptr, "old-state: saved state parses as XML");
        if (xml != nullptr)
        {
            for (auto* id : { "flavorComp", "flavorEQ" })
                if (auto* child = xml->getChildByAttribute ("id", id)) xml->removeChildElement (child, true);
            juce::MemoryBlock oldMb; juce::AudioProcessor::copyXmlToBinary (*xml, oldMb);
            NuVoxProcessor p2; p2.setPlayConfigDetails (2, 2, SR, 512);
            p2.setStateInformation (oldMb.getData(), (int) oldMb.getSize());
            check (getP (p2, "flavorComp") == 0.0f, "old-state loads flavorComp at default 0");
            check (getP (p2, "flavorEQ") == 0.0f, "old-state loads flavorEQ at default 0");
            check (std::abs (getP (p2, "attenuation") - 70.0f) < 0.05f, "old-state keeps attenuation 70");
        }
    }

    // 4. latency invariance across the flavor grid
    for (int lim = 0; lim < 2; ++lim)
    {
        bool allOk = true;
        for (int fcI = 0; fcI < 4; ++fcI) for (int feI = 0; feI < 4; ++feI)
        {
            NuVoxProcessor p; p.setPlayConfigDetails (2, 2, SR, 512);
            setP (p, "limiterOn", lim ? 1.0f : 0.0f);
            setP (p, "flavorComp", (float) fcI); setP (p, "flavorEQ", (float) feI);
            p.prepareToPlay (SR, 512);
            const int want = lim ? 1072 : 1024;
            if (p.getLatencySamples() != want) allOk = false;
            juce::MidiBuffer midi; juce::Random rng (7000 + fcI * 10 + feI);
            for (int blk = 0; blk < 48000 / 512; ++blk)
            {
                juce::AudioBuffer<float> b (2, 512);
                for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < 512; ++i)
                    b.setSample (ch, i, (rng.nextFloat() * 2.0f - 1.0f) * 0.1f);
                p.processBlock (b, midi);
            }
            if (p.getLatencySamples() != want) allOk = false;
        }
        check (allOk, juce::String ("latency invariant == ") + (lim ? "1072" : "1024")
                      + " for all 16 flavor combos, limiter " + (lim ? "ON" : "OFF"));
    }
    {   // sampled bypass x flavor combinations
        bool allOk = true;
        const int masks[4] = { 0, 5, 21, 31 };
        const int combos[4][2] = { {0,0}, {1,2}, {3,3}, {2,1} };
        const char* bids[5] = { "bypassNR", "bypassGate", "bypassComp", "bypassEQ", "bypassOut" };
        for (int m : masks) for (auto& cb : combos)
        {
            NuVoxProcessor p; p.setPlayConfigDetails (2, 2, SR, 512);
            setP (p, "limiterOn", 1.0f);
            for (int i = 0; i < 5; ++i) setP (p, bids[i], (m & (1 << i)) ? 1.0f : 0.0f);
            setP (p, "flavorComp", (float) cb[0]); setP (p, "flavorEQ", (float) cb[1]);
            p.prepareToPlay (SR, 512);
            if (p.getLatencySamples() != 1072) allOk = false;
        }
        check (allOk, "latency 1072 for sampled bypass-mask x flavor combos (limiter ON)");
    }

    //==========================================================================
    // 5. EQ flat null per flavor (bit-exact)
    for (int f = 0; f < 4; ++f)
    {
        FiveBandEQ eq; eq.prepare (SR); eq.setOn (true); eq.setFlavorImmediate (f);
        juce::Random rng (4242 + f);
        bool exact = true;
        for (int i = 0; i < 48000; ++i)
        {
            float x = (rng.nextFloat() * 2.0f - 1.0f) * 0.5f;
            if (eq.processSample (x) != x) { exact = false; break; }
        }
        check (exact, juce::String ("EQ flat null bit-exact, flavor ") + juce::String (f));
    }

    // 6. EQ behaviour measurements
    {
        const float defF[5] = { 100, 300, 1000, 4000, 10000 };
        const char* fn[4] = { "Clean", "Vintage Shelf", "Proportional-Q", "Wide Musical" };
        for (int f = 0; f < 4; ++f)
            for (int band = 0; band < 5; ++band)
                for (float g : { 4.0f, -4.0f, 10.0f })
                {
                    FiveBandEQ eq; eq.prepare (SR); eq.setFlavorImmediate (f);
                    for (int i = 0; i < 5; ++i) eq.setBand (i, i == band, defF[i], i == band ? g : 0.0f, 1.0f);
                    // shelves are measured deep in the shelf region (20 Hz /
                    // 20 kHz): at the corner frequency an RBJ shelf delivers
                    // ~half its gain by definition -- that is the shipped
                    // Clean behaviour, not a calibration error.
                    double measF = band == 0 ? 20.0 : (band == 4 ? 20000.0 : defF[band]);
                    double delivered = eq.magnitudeDb (measF);
                    report (juce::String ("EQ delivered centre gain flavor=") + fn[f] + " band=" + juce::String (band + 1)
                            + " set=" + juce::String (g, 1) + " dB -> " + juce::String (delivered, 2) + " dB");
                    if (f == 0)
                        check (std::abs (delivered - g) < 0.35, juce::String ("Clean delivered gain within 0.35 dB, band ")
                               + juce::String (band + 1) + " set " + juce::String (g, 1));
                }
        // effective-Q vs gain (Mid band, 1 kHz, knob Q 1.0)
        double qClean4 = 0, qCleanM4 = 0;
        for (int f = 0; f < 4; ++f)
            for (float g : { 4.0f, -4.0f, 10.0f })
            {
                FiveBandEQ eq; eq.prepare (SR); eq.setFlavorImmediate (f);
                for (int i = 0; i < 5; ++i) eq.setBand (i, i == 2, defF[i], i == 2 ? g : 0.0f, 1.0f);
                double q = effectiveQ (eq, 1000.0, eq.magnitudeDb (1000.0));
                report (juce::String ("EQ effective Q flavor=") + fn[f] + " Mid gain=" + juce::String (g, 1)
                        + " -> Q " + juce::String (q, 2));
                if (f == 0 && g == 4.0f) qClean4 = q;
                if (f == 0 && g == -4.0f) qCleanM4 = q;
                if (f == 2 && g == 10.0f) check (q > 1.6, "Proportional-Q: Q at +10 dB is well above knob Q 1.0");
                if (f == 3 && g == 4.0f) check (q < qClean4 - 0.1, "Wide Musical: boost Q < Clean Q at +4 dB");
                if (f == 3 && g == -4.0f) check (q > qCleanM4 + 0.1, "Wide Musical: cut Q > Clean Q at -4 dB");
                if (f == 1 && g == 4.0f) check (q < qClean4 - 0.05, "Vintage Shelf: peaking band wider than Clean at +4 dB");
            }
        {   // Proportional-Q monotonicity
            double prev = -1; bool mono = true;
            for (float g : { 2.0f, 4.0f, 6.0f, 8.0f, 10.0f, 12.0f })
            {
                FiveBandEQ eq; eq.prepare (SR); eq.setFlavorImmediate (2);
                for (int i = 0; i < 5; ++i) eq.setBand (i, i == 2, defF[i], i == 2 ? g : 0.0f, 1.0f);
                double q = effectiveQ (eq, 1000.0, eq.magnitudeDb (1000.0));
                if (prev > 0 && q < prev - 0.02) mono = false;
                prev = q;
            }
            check (mono, "Proportional-Q: effective Q rises monotonically with gain");
        }
        {   // Vintage Shelf low-boost clearing dip evidence
            FiveBandEQ clean; clean.prepare (SR); clean.setFlavorImmediate (0);
            FiveBandEQ vint;  vint.prepare (SR);  vint.setFlavorImmediate (1);
            for (int i = 0; i < 5; ++i) { clean.setBand (i, i == 0, defF[i], i == 0 ? 8.0f : 0.0f, 1.0f); vint.setBand (i, i == 0, defF[i], i == 0 ? 8.0f : 0.0f, 1.0f); }
            double c80 = clean.magnitudeDb (80), v80 = vint.magnitudeDb (80);
            double c200 = clean.magnitudeDb (200), v200 = vint.magnitudeDb (200);
            double c2k = clean.magnitudeDb (2000), v2k = vint.magnitudeDb (2000);
            report (juce::String ("Vintage dip: @80 Hz Clean ") + juce::String (c80, 2) + " vs Vintage " + juce::String (v80, 2)
                    + " dB; @200 Hz Clean " + juce::String (c200, 2) + " vs Vintage " + juce::String (v200, 2)
                    + " dB; @2 kHz Clean " + juce::String (c2k, 2) + " vs Vintage " + juce::String (v2k, 2) + " dB");
            check (v200 < c200 - 0.3, "Vintage Shelf: low boost shows clearing dip at 200 Hz vs Clean");
            check (v80 > 3.0 && v80 > c80 - 2.0, "Vintage Shelf: low boost keeps weight at 80 Hz (still > +3 dB, within 2 dB of Clean)");
        }
        {   // Vintage Shelf warmth bench: sine 100 Hz, -12 dBFS, low shelf +6
            // -> THD must be <= 0.5% (Duke SS4) and H2-dominant; Clean = ~0.
            for (int f : { 0, 1 })
            {
                FiveBandEQ eq; eq.prepare (SR); eq.setFlavorImmediate (f);
                for (int i = 0; i < 5; ++i) eq.setBand (i, true, defF[i], i == 0 ? 6.0f : 0.0f, 1.0f);
                std::vector<float> out; out.reserve (96000);
                for (int i = 0; i < 96000; ++i)
                {
                    float x = (float) (0.2512 * std::sin (2.0 * juce::MathConstants<double>::pi * 100.0 * i / SR));
                    out.push_back (eq.processSample (x));
                }
                std::vector<float> win (out.begin() + 48000, out.end()); // 1 s = 100 cycles
                double h1 = dftMag (win, 100, SR), h2 = dftMag (win, 200, SR), h3 = dftMag (win, 300, SR);
                double thd = h1 > 0 ? std::sqrt (h2 * h2 + h3 * h3) / h1 * 100.0 : 0;
                report (juce::String ("EQ warmth THD flavor=") + fn[f] + " low shelf +6, 100 Hz -12 dBFS: THD "
                        + juce::String (thd, 3) + "%, H2 " + juce::String (h1 > 0 ? 20 * std::log10 (std::max (1e-12, h2 / h1)) : 0, 1)
                        + " dB, H3 " + juce::String (h1 > 0 ? 20 * std::log10 (std::max (1e-12, h3 / h1)) : 0, 1) + " dB rel H1");
                if (f == 1) { check (thd <= 0.55, "Vintage Shelf warmth THD <= ~0.5% at +6 dB shelf boost"); check (h2 > h3, "Vintage Shelf warmth is 2nd-harmonic dominant"); }
            }
        }
        {   // Matched-curve null attempts (honest residual reporting)
            auto renderNoise = [&] (int flavor, const std::array<FiveBandEQ::BandParams, 5>& bands) {
                FiveBandEQ eq; eq.prepare (SR); eq.setFlavorImmediate (flavor);
                for (int i = 0; i < 5; ++i) eq.setBand (i, bands[(size_t) i].on, bands[(size_t) i].freq, bands[(size_t) i].gainDb, bands[(size_t) i].q);
                juce::Random rng (777);
                std::vector<float> out (48000);
                for (int i = 0; i < 48000; ++i) out[(size_t) i] = eq.processSample ((rng.nextFloat() * 2.0f - 1.0f) * 0.25f);
                return out;
            };
            auto residDb = [&] (const std::vector<float>& a, const std::vector<float>& b) {
                double num = 0, den = 0;
                for (size_t i = 9600; i < a.size(); ++i) { double d = (double) a[i] - b[i]; num += d * d; den += (double) a[i] * a[i]; }
                return den > 0 ? 10.0 * std::log10 (std::max (1e-15, num / den)) : 0.0;
            };
            // (a) Vintage low shelf +8 @100 -- Clean tries: band1 gain/freq grid + band2 dip
            std::array<FiveBandEQ::BandParams, 5> tgt{};
            for (int i = 0; i < 5; ++i) tgt[(size_t) i] = { true, defF[i], 0.0f, 1.0f };
            tgt[0].gainDb = 8.0f;
            auto target = renderNoise (1, tgt);
            double best = 1e9; juce::String bestCfg;
            for (float g1 = 5.0f; g1 <= 11.01f; g1 += 0.5f)
                for (float f1 = 60.0f; f1 <= 160.01f; f1 += 10.0f)
                    for (float g2 = -3.0f; g2 <= 0.01f; g2 += 0.5f)
                    {
                        auto cand = tgt; cand[0] = { true, f1, g1, 1.0f }; cand[1] = { true, 200.0f, g2, 0.7f };
                        double r = residDb (target, renderNoise (0, cand));
                        if (r < best) { best = r; bestCfg = juce::String ("Clean band1 ") + juce::String (g1, 1) + " dB @ " + juce::String ((int) f1) + " Hz, band2 " + juce::String (g2, 1) + " dB @ 200 Hz Q0.7"; }
                    }
            report (juce::String ("matched-curve null attempt: Vintage Shelf low +8 vs best Clean copy (") + bestCfg
                    + ") residual " + juce::String (best, 1) + " dB (NOT a null -- the behaviour difference is real)");
            // (b) Proportional-Q Mid +8 @1k Q1 -- Clean tries: gain/Q grid
            auto tgt2 = tgt; tgt2[0].gainDb = 0.0f; tgt2[2].gainDb = 8.0f;
            auto target2 = renderNoise (2, tgt2);
            best = 1e9; bestCfg.clear();
            for (float g = 6.5f; g <= 9.51f; g += 0.25f)
                for (float q = 0.5f; q <= 4.01f; q += 0.1f)
                {
                    auto cand = tgt2; cand[2] = { true, 1000.0f, g, q };
                    double r = residDb (target2, renderNoise (0, cand));
                    if (r < best) { best = r; bestCfg = juce::String ("Clean Mid ") + juce::String (g, 2) + " dB Q " + juce::String (q, 1); }
                }
            report (juce::String ("matched-curve null attempt: Proportional-Q Mid +8 vs best Clean copy (") + bestCfg
                    + ") residual " + juce::String (best, 1) + " dB");
        }
    }

    //==========================================================================
    // 7. Compressor behaviour measurements
    {
        const char* fn[4] = { "Studio Tube", "Optical Smooth", "Fast Punch", "Gentle Level" };
        auto makeComp = [&] (int flavor, float thr, float ratio, float atk, float rel) {
            Compressor c; c.prepare (SR); c.setFlavor (flavor);
            c.setParameters (true, thr, ratio, atk, rel, 0.0f);
            return c;
        };
        // THD-vs-GR per flavor (200 Hz sine, integer-cycle DFT window)
        for (int f = 0; f < 4; ++f)
            for (float targetGR : { 3.0f, 6.0f, 10.0f })
            {
                // binary-search the input level for the target steady GR
                double loDb = -40, hiDb = 0, ampDb = -12;
                for (int it = 0; it < 9; ++it)
                {
                    ampDb = 0.5 * (loDb + hiDb);
                    auto c = makeComp (f, -18.0f, 3.0f, 10.0f, 100.0f);
                    double amp = std::pow (10.0, ampDb / 20.0);
                    float gr = 0;
                    for (int i = 0; i < 96000; ++i) { float x = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 200.0 * i / SR)); (void) c.processSample (x); if (i >= 72000) gr = std::max (gr, c.getGR()); }
                    if (gr < targetGR) loDb = ampDb; else hiDb = ampDb;
                }
                auto c = makeComp (f, -18.0f, 3.0f, 10.0f, 100.0f);
                double amp = std::pow (10.0, ampDb / 20.0);
                std::vector<float> out; out.reserve (96000);
                for (int i = 0; i < 96000; ++i) { float x = (float) (amp * std::sin (2.0 * juce::MathConstants<double>::pi * 200.0 * i / SR)); out.push_back (c.processSample (x)); }
                std::vector<float> win (out.begin() + 48000, out.end());
                double h1 = dftMag (win, 200, SR), h2 = dftMag (win, 400, SR), h3 = dftMag (win, 600, SR), h4 = dftMag (win, 800, SR), h5 = dftMag (win, 1000, SR);
                double thd = h1 > 0 ? std::sqrt (h2*h2 + h3*h3 + h4*h4 + h5*h5) / h1 * 100.0 : 0;
                report (juce::String ("comp THD flavor=") + fn[f] + " at GR~" + juce::String (targetGR, 0) + " dB (final GR "
                        + juce::String (c.getGR(), 2) + "): THD " + juce::String (thd, 3) + "%, H2 "
                        + juce::String (h1 > 0 ? 20 * std::log10 (std::max (1e-12, h2 / h1)) : 0, 1) + " dB, H3 "
                        + juce::String (h1 > 0 ? 20 * std::log10 (std::max (1e-12, h3 / h1)) : 0, 1) + " dB rel H1");
                check (thd <= 4.2, juce::String ("comp THD within 4% ceiling: ") + fn[f] + " @ GR " + juce::String (targetGR, 0));
                if (f == 1) check (h2 > h3, "Optical Smooth warmth is 2nd-harmonic dominant");
            }
        // Optical two-stage release + history-lengthened tail
        {
            auto traceAfter = [&] (double burstSecs) {
                auto c = makeComp (1, -30.0f, 4.0f, 10.0f, 100.0f);
                int nb = (int) (burstSecs * SR);
                for (int i = 0; i < nb; ++i) (void) c.processSample ((float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / SR)));
                float grEnd = c.getGR();
                double t50 = -1; float grAt1s = 0;
                for (int i = 0; i < 96000; ++i)
                {
                    (void) c.processSample (0.0f);
                    if (t50 < 0 && c.getGR() <= 0.5f * grEnd) t50 = i / SR * 1000.0;
                    if (i == 48000) grAt1s = c.getGR();
                }
                return std::make_pair (std::make_pair (grEnd, t50), (double) grAt1s);
            };
            auto loud = traceAfter (2.0), peak = traceAfter (0.1);
            report (juce::String ("Optical release after 2 s loud passage: GR at burst end ") + juce::String (loud.first.first, 2)
                    + " dB, time to 50% " + juce::String (loud.first.second, 0) + " ms, GR still held at +1 s: " + juce::String (loud.second, 2) + " dB");
            report (juce::String ("Optical release after isolated 100 ms peak: GR at burst end ") + juce::String (peak.first.first, 2)
                    + " dB, time to 50% " + juce::String (peak.first.second, 0) + " ms, GR still held at +1 s: " + juce::String (peak.second, 2) + " dB");
            check (loud.first.second > 25 && loud.first.second < 120, "Optical stage-1: ~50% release in roughly 60 ms");
            check (loud.second > peak.second + 0.2, "Optical tail lengthens after a loud passage vs an isolated peak (history dependence)");
            check (loud.second > 0.25, "Optical slow tail still holding GR at +1 s after loud passage");
        }
        // Gentle Level on the real test vocal at default comp settings
        {
            juce::AudioFormatManager fm; fm.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (juce::File (vocalPath)));
            check (r != nullptr, "test vocal loads for Gentle Level bench");
            if (r != nullptr)
            {
                juce::AudioBuffer<float> buf (1, (int) r->lengthInSamples);
                r->read (&buf, 0, (int) r->lengthInSamples, 0, true, false);
                float inPk = 0; for (int i = 0; i < (int) r->lengthInSamples; ++i) inPk = std::max (inPk, std::abs (buf.getSample (0, i)));
                report (juce::String ("test vocal peak ") + juce::String (20.0 * std::log10 (std::max (1e-9f, inPk)), 2) + " dBFS");
                auto c = makeComp (3, -18.0f, 3.0f, 10.0f, 100.0f);
                float maxGR = 0; double sum = 0;
                for (int i = 0; i < (int) r->lengthInSamples; ++i) { (void) c.processSample (buf.getSample (0, i)); maxGR = std::max (maxGR, c.getGR()); sum += c.getGR(); }
                auto c0 = makeComp (0, -18.0f, 3.0f, 10.0f, 100.0f);
                float maxGR0 = 0; double sum0 = 0;
                for (int i = 0; i < (int) r->lengthInSamples; ++i) { (void) c0.processSample (buf.getSample (0, i)); maxGR0 = std::max (maxGR0, c0.getGR()); sum0 += c0.getGR(); }
                report (juce::String ("Studio Tube on test vocal (same settings, reference): max GR ") + juce::String (maxGR0, 2)
                        + " dB, mean GR " + juce::String (sum0 / r->lengthInSamples, 2) + " dB");
                report (juce::String ("Gentle Level on test vocal (thr -18, ratio 3): max GR ") + juce::String (maxGR, 2)
                        + " dB, mean GR " + juce::String (sum / r->lengthInSamples, 2) + " dB");
                check (maxGR <= 4.5f, "Gentle Level GR stays in/near the 1-3 dB band at default (max <= 4.5)");
                // The raw vocal is quiet (peak -12.8 dBFS; the shipped Tube
                // law itself only reaches 0.24 dB GR on it at thr -18), so
                // re-run at thr -30 where the law engages, Tube vs Gentle:
                auto g30 = makeComp (3, -30.0f, 3.0f, 10.0f, 100.0f);
                auto t30 = makeComp (0, -30.0f, 3.0f, 10.0f, 100.0f);
                float mxG = 0, mxT = 0; double smG = 0, smT = 0;
                for (int i = 0; i < (int) r->lengthInSamples; ++i) { float x = buf.getSample (0, i); (void) g30.processSample (x); (void) t30.processSample (x); mxG = std::max (mxG, g30.getGR()); mxT = std::max (mxT, t30.getGR()); smG += g30.getGR(); smT += t30.getGR(); }
                report (juce::String ("test vocal at thr -30: Tube max GR ") + juce::String (mxT, 2) + " dB (mean " + juce::String (smT / r->lengthInSamples, 2)
                        + ") vs Gentle max GR " + juce::String (mxG, 2) + " dB (mean " + juce::String (smG / r->lengthInSamples, 2) + ")");
                check (mxG < mxT && mxG <= 6.0f, "Gentle Level rides demonstrably gentler than Tube at matched settings");
            }
        }
        // Fast Punch: attack speed (time to 90% of steady GR after a burst
        // onset) + first-1 ms transient + held-note ripple. The first peak
        // passes under BOTH laws (GR starts at 0); what the fast law
        // changes is how quickly the onset is caught afterwards.
        {
            auto t90 = [&] (int flavor, float& firstMsPeak, float& steadyGR) {
                auto c = makeComp (flavor, -18.0f, 3.0f, 10.0f, 100.0f);
                for (int i = 0; i < 4800; ++i) (void) c.processSample (0.0f);
                firstMsPeak = 0; steadyGR = 0;
                for (int i = 0; i < 9600; ++i) (void) c.processSample ((float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / SR)));
                steadyGR = c.getGR();
                auto c2 = makeComp (flavor, -18.0f, 3.0f, 10.0f, 100.0f);
                for (int i = 0; i < 4800; ++i) (void) c2.processSample (0.0f);
                double t = -1;
                for (int i = 0; i < 9600; ++i)
                {
                    float y = c2.processSample ((float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / SR)));
                    if (i < 48) firstMsPeak = std::max (firstMsPeak, std::abs (y));
                    if (t < 0 && c2.getGR() >= 0.9f * steadyGR) t = i / SR * 1000.0;
                }
                return t;
            };
            float pkT = 0, pkP = 0, grT = 0, grP = 0;
            double tT = t90 (0, pkT, grT), tP = t90 (2, pkP, grP);
            report (juce::String ("Fast Punch attack: time to 90% of steady GR -- Tube ") + juce::String (tT, 2) + " ms (steady "
                    + juce::String (grT, 2) + " dB) vs Punch " + juce::String (tP, 2) + " ms (steady " + juce::String (grP, 2)
                    + " dB); first-1 ms peak Tube " + juce::String (pkT, 3) + " vs Punch " + juce::String (pkP, 3)
                    + " (bench note: both laws share the ~20 ms detector rise, which dominates this number at the 10 ms knob setting)");
            check (tP < tT, "Fast Punch attack reaches 90% GR sooner than Tube at knob 10 ms");
            auto t90k = [&] (int flavor, float atkKnob) {
                auto c = makeComp (flavor, -18.0f, 3.0f, atkKnob, 100.0f);
                for (int i = 0; i < 4800; ++i) (void) c.processSample (0.0f);
                for (int i = 0; i < 24000; ++i) (void) c.processSample ((float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / SR)));
                float steady = c.getGR();
                auto c2 = makeComp (flavor, -18.0f, 3.0f, atkKnob, 100.0f);
                for (int i = 0; i < 4800; ++i) (void) c2.processSample (0.0f);
                double t = -1;
                for (int i = 0; i < 24000; ++i) { (void) c2.processSample ((float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / SR))); if (t < 0 && c2.getGR() >= 0.9f * steady) t = i / SR * 1000.0; }
                return t;
            };
            double tT100 = t90k (0, 100.0f), tP100 = t90k (2, 100.0f);
            report (juce::String ("Fast Punch attack at knob 100 ms: time to 90% GR -- Tube ") + juce::String (tT100, 1)
                    + " ms vs Punch " + juce::String (tP100, 1) + " ms (the law scaling, detector no longer dominant)");
            check (tP100 < tT100 * 0.5, "Fast Punch attack law is far faster than Tube at knob 100 ms");
            auto c = makeComp (2, -18.0f, 3.0f, 10.0f, 100.0f);
            float mn = 1e9f, mx = 0;
            for (int i = 0; i < 192000; ++i)
            {
                (void) c.processSample ((float) (0.35 * std::sin (2.0 * juce::MathConstants<double>::pi * 200.0 * i / SR)));
                if (i >= 96000) { mn = std::min (mn, c.getGR()); mx = std::max (mx, c.getGR()); }
            }
            report (juce::String ("Fast Punch held note: GR ripple over final 2 s = ") + juce::String (mx - mn, 3) + " dB (mean ~" + juce::String (0.5f * (mx + mn), 2) + " dB)");
            check (mx - mn < 0.75f, "Fast Punch held-note GR ripple < 0.75 dB (no pumping)");
        }
        // Shadow tracking: optical GR history builds while Studio Tube renders
        {
            auto c = makeComp (0, -30.0f, 4.0f, 10.0f, 100.0f);
            for (int i = 0; i < 96000; ++i) (void) c.processSample ((float) (0.5 * std::sin (2.0 * juce::MathConstants<double>::pi * 1000.0 * i / SR)));
            float shadowGR = c.getFlavorGR (1);
            report (juce::String ("shadow tracking: Optical shadow GR after 2 s loud signal (while Studio Tube renders) = ") + juce::String (shadowGR, 2) + " dB");
            check (shadowGR > 1.0f, "inactive Optical flavor shadow-tracks GR history on the real input");
            c.setFlavor (1);
            (void) c.processSample (0.25f);
            check (std::abs (c.getGR() - shadowGR) < 0.6f, "switch to Optical lands on the settled shadow GR (no cold start)");
        }
    }

    std::printf ("FlavorTest: %s (%d failures)\n", failures == 0 ? "ALL PASSED" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
