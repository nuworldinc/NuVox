# Duke's Verification — NuVox v1.0.0
### Phase 3: the finished DSP, tested against Duke's Phase 1 criteria (Duke-Spec.md)
### Dec 6, 2026 — test harness: NuVoxTest (runs the real NoiseReducer code, not a mock-up)

Test signal (48 kHz): fan/AC-style noise + 120 Hz hum at −30 dBFS RMS, a voice-like
harmonic signal (f0 = 120 Hz, syllabic bursts) laid over it, noise-only passages
before and after. Working settings: Attenuation 70 %, Ambience 0, Noise mode,
unless a criterion says otherwise.

| # | Criterion (Duke's bar) | Result | Measured |
|---|---|---|---|
| 0 | Unity passthrough at Attenuation 0 (plumbing check) | **PASS** | level diff −0.01 dB, ripple 0.14 dB |
| L | Latency is honest — measured delay equals reported | **PASS** | 1024 samples measured, 1024 reported (≈21 ms @ 48 kHz) |
| 1 | Noise reduced ≥ 10 dB in noise-only passages | **PASS** | A: 20.0 dB, C: 10.7 dB |
| 2 | Noise reduced *under* the voice too (not gate-only) | **PASS** | 4.2 dB at inter-harmonic frequencies during a voice burst |
| 3 | Voice natural — harmonics within ±2 dB | **PASS** | −1.95 dB (inside the bar, close to it — see note) |
| 4 | No over-gating — no level collapse inside bursts | **PASS** | worst 10 ms window −20.3 dB vs burst median −15.1 dB (the gap is the noise reduction itself, no dropouts) |
| 5 | No pumping — noise floor steady | **PASS** | 50 ms RMS std 0.60 dB (bar: < 1.5 dB) |
| 6 | Ambience control works — ≥ 3 dB extra in the 150–900 Hz room band | **PASS** | 9.6 dB (Ambience 0) → 14.4 dB (Ambience 85): +4.8 dB |

**Verdict: ALL CRITERIA PASSED.**

Duke's honest notes:

- **Criterion 3 passes close to the line (−1.95 dB against a ±2 dB bar).** At
  Attenuation 70 the strongest setting range costs the voice a touch of level.
  At the recommended working settings (Attenuation ~50) the loss is smaller.
  This is the normal trade of this class of processor — the C-Vox has the same
  behaviour pushed hard — but Sonny should A/B with the bypass and set by ear.
- Criteria were verified on **synthetic test signals** built to Duke's spec,
  plus a VST3 binary check (the built .so exports the standard
  `GetPluginFactory` entry point). The plugin has **not** yet been loaded in a
  real DAW session or tested on Sonny's own vocal recordings — that is the
  next listening step, and it's Sonny's ear that gives the final verdict.
- Two real bugs were caught and fixed during the build, worth knowing about:
  (1) JUCE 8's FFT corrupts data if the same buffer is used in and out —
  the DSP now ping-pongs between two buffers (verified: roundtrip error went
  from ~4×10¹⁰ to exactly 0); (2) the first gain law could eat a steady tone
  and was too weak on real noise — rebuilt with bias compensation and
  voice protection, which is the version that passed above.
- **AAX / Pro Tools status is unchanged and stated plainly in the README:**
  no AAX in this build — it needs Avid's AAX SDK + PACE signing. VST3 +
  standalone are what's delivered, plus full source.

---

## Addendum — v1.0.1 re-verification (Dec 6, 2026)

**Why:** the Dec 6 before/after test on Sonny's Nov 29 phone video exposed a
startup bug in v1.0.0 — the file's ~108 ms of digital silence filled the
tracker's settle window, estimates locked at zero, output was bit-transparent.
Victor's fix gates the learning on frame level (−80 dBFS RMS): silent frames
no longer update the estimate or count toward the settle window.

**Bench re-run (NuVoxTest, same harness, same signal):** all 8 criteria PASS
with numbers identical to v1.0.0 — unity −0.01 dB, latency 1024, noise-only
20.0 / 10.7 dB, under-voice 4.2 dB, harmonics −1.95 dB, no over-gating, no
pumping (0.60 dB std), ambience +4.8 dB. The fix changed nothing that was
already working.

**New check 7 — silent-head startup (NuVoxStartupTest):** Duke-style signal
with a 0.5 s digital-silence head, Attenuation 70. PASS on all three bars:
engages after the silence (noise passage reduced 16.7 dB, bar ≥ 10), output
not bit-transparent (max abs diff 0.097, bar > 0.001), voice harmonics
preserved (−1.50 dB, bar ±2).

**Real-file proof (the original failing test, untrimmed):** the Nov 29 video
audio fed in exactly as it came — 108.1 ms silent head intact, no trim —
through the fixed code at Duke's working settings (Attenuation 50, Ambience
0, Noise mode). The quiet gap (~10.6 s in): floor −48.2 dBFS → −52.4 dBFS
(−4.2 dB; v1.0.0 only reached −50.6 *with* the head trimmed off by hand).
Loud singing section (8.5–9.5 s): −17.70 → −18.01 dBFS (−0.31 dB — voice and
music preserved). Whole file: −0.25 dB. Files: before-v1.0.1.mp3,
after-v1.0.1.mp3, ab--v1.0.1--before-then-after--seconds-8.5-to-12.5.mp3.
