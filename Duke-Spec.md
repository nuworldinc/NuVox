# Duke's Spec — Vocal Noise & Ambience Reduction Plugin
### Phase 1 research by Duke (Sound), NuWorld Inc. AI Team — Dec 6, 2026
### Working name: **NuVox** (working name only — flagged for Sonny's pick)

---

## 1. What Duke studied: how the UAD C-Suite C-Vox works

Reference: Universal Audio C-Suite C-Vox Noise & Ambience Reduction (the plugin in the
video Sonny sent, https://youtu.be/EQ_xo3-Iwhc), from UA's product page and reviews.

Facts from public sources:

- **What it is:** a real-time vocal noise & ambience reducer, developed by C-Suite Audio
  for Universal Audio using noise-suppression technology designed by **CEDAR Audio**,
  tuned specifically for the human voice. Released May 2021. Runs on Apollo / UAD-2 DSP
  hardware (AAX / VST / AU inside the DAW), priced ~$349.
- **Purpose:** clean the vocal *while tracking* (or first in the mix chain), before EQ,
  compression and other effects amplify the room. Made for untreated rooms — garages,
  bedrooms, home studios, livestream vocal chains.
- **Targets:** steady background noise — fans, air conditioning, refrigerators, traffic —
  plus room tone, room coloration and unwanted reverb ("boxy" small-room sound; the room
  control works hardest in the lower-mid frequencies where room sound lives).
- **Beyond a gate:** it does NOT just mute below a threshold. It continuously reduces the
  noise floor *while the singer is singing*, so noise stays down under the vocal instead
  of riding underneath it the way it does with a gate. UA's line: "silence the noise
  without over-gating."
- **No noise fingerprint:** there is no "learn" / profiling step. It adapts to the room
  noise continuously, on the fly, updating as the audio passes through — so it avoids the
  smearing of older fixed-snapshot subtraction.
- **Controls — deliberately just two knobs and a switch:**
  - **Attenuation** — how much the steady background noise is reduced.
  - **Ambience** — how much room tone / reverb / room coloration is reduced.
  - **Noise / Room mode switch** — Noise mode is tuned for general background noise in
    small studios; Room mode is optimised to remove room tone and resonances.
  - Plus a simple frequency display showing noise vs. wanted sound.
- **Latency:** near-zero (it runs while you track). This is the one place a
  software-only spectral design cannot fully match CEDAR-on-DSP — see §5.
- **Known limits (from reviews):** capture-stage tool, not a repair suite — no spectral
  editing, does not fix clicks, plosives or one-off noises. Pushed too far it can start
  to sound gated, so it is set by ear.

## 2. What our plugin must do (Duke's requirements)

For Sonny's use: his own vocal recordings and livestream-style vocal chain — a singer
recording in a real room, not a treated booth. It must:

1. Reduce **steady noise** (fan, AC, fridge hum, computer, traffic rumble) in real time,
   continuously — including underneath the vocal, not only in the gaps.
2. Reduce **room ambience** (room tone, early reflections, boxy low-mid buildup) so the
   vocal sounds closer and drier, without thinning the voice itself.
3. Need **no fingerprint / learn step** — plug in, sing, it adapts on its own like C-Vox.
4. Stay **musical**: the voice keeps its natural tone and level; no underwater / robotic
   artifacts, no choppy over-gating, no pumping.
5. Be **simple to drive**: two main knobs + a mode switch, like the reference. A working
   singer should set it in seconds, by ear.
6. Sit **first in the vocal chain** in Pro Tools (and any other DAW), mono or stereo,
   at any common sample rate (44.1k–96k).

## 3. Controls (kept small and musical — Duke's call)

| Control | Range | What it does |
|---|---|---|
| **Attenuation** | 0–100 % | Depth of steady-noise reduction. 0 = off, ~50 = working setting, 100 = maximum. |
| **Ambience** | 0–100 % | Depth of room/reverb reduction, weighted to the low-mid room band. |
| **Mode** | Noise / Room | Noise = general background noise. Room = extra weight on room tone & resonances. |
| **Bypass** | on/off | Clean bypass for A/B. |

Plus a simple live display (input spectrum vs. reduced spectrum) in the spirit of the
C-Vox display. No other knobs in v1 — depth lives under the hood, tuned by Duke's
criteria below, not exposed as clutter.

## 4. Pass / fail criteria (Duke will test against these — Phase 3)

Test signal: fan/AC-style steady noise + 120 Hz hum at ≈ −30 dBFS RMS, a voice-like
harmonic signal (f0 ≈ 120 Hz, syllabic amplitude pattern), noise-only passages before
and after the "voice."

| # | Criterion | Pass bar |
|---|---|---|
| 1 | **Noise reduced** | Noise-only passages measure **≥ 10 dB quieter** after processing at Attenuation 70 %, Ambience 0. |
| 2 | **Reduction works under the voice too** | Noise component during the voice passage is measurably reduced (not gate-only behaviour) — checked via the noise-band energy around the harmonics. |
| 3 | **Voice natural / preserved** | Voice harmonic energy after processing within **±2 dB** of before at working settings (Attenuation 70 %). |
| 4 | **No over-gating** | No dropouts: in the voice passage, short-term output level never collapses toward silence between syllables beyond the noise reduction itself; gain changes are smooth (no zipper/chop in the gain trace). |
| 5 | **No pumping** | In noise-only passages, short-term output RMS is steady (low variance) — the noise floor doesn't breathe up and down. |
| 6 | **Ambience control works** | Raising Ambience measurably increases reduction in the 150–900 Hz room band on a room-tone-like signal. |
| 7 | **Latency is honest** | Reported latency matches the real processing delay, and the number is printed in the README — no pretending it's zero. |

## 5. Honest engineering notes (Duke + Victor agree)

- C-Vox's CEDAR algorithm is proprietary and runs on UAD DSP. We are building our own
  DSP in that spirit (adaptive spectral noise reduction), **not** copying CEDAR code.
- A spectral (FFT) design needs a small look-ahead buffer. Ours is one 1024-sample FFT
  frame ≈ **21 ms at 48 kHz**. Fine for mixing and for most tracking through a DAW;
  it is not the near-zero latency of the UAD hardware path, and we will say so plainly.
- Pro Tools' native format is **AAX**, which needs Avid's AAX SDK + PACE signing.
  The JUCE project will be structured so AAX can be added the day that SDK is in hand;
  until then VST3 (and AU on a Mac build) are the deliverable formats, and the README
  must state exactly that.
