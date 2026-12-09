# NuVox — Vocal Noise & Ambience Reduction
### (Working name — Sonny, this is yours to rename. Say the word and we'll rebrand it.)

## Changelog

**v1.2.0 — flavor selectors.** Two new selectors on the v1.1.0 chain: Compressor FLAVOR (Studio Tube / Optical Smooth / Fast Punch / Gentle Level) and EQ FLAVOR (Clean / Vintage Shelf / Proportional-Q / Wide Musical). Both default to the first entry (Studio Tube / Clean), and at those defaults the sound is bit-identical to v1.1.0. Everything else — chain, latency (1024 / 1072 samples @ 48 kHz), formats, manufacturer (Nu Legacy) — is unchanged from v1.1.0 below.

**v1.1.0 — the full vocal chain (by Nu Legacy).** Chain order: Hum removal (Off/Auto/60/50) -> Noise Reduction (stronger on hiss, voice protected) -> Gate/Expander (defaults off; Expander is the gentle default mode — if it clips word endings, LOWER the threshold first) -> Compressor (tube/vari-mu character: it leans in gradually around the threshold — that's the tube way; the warmth is built in and grows with the compression, there is no warmth knob; Threshold -18 dB, Ratio 3:1, Attack 10 ms, Release 100 ms, Makeup 0 default, +3 dB suggested by ear) -> 5-band EQ (Low/Low Mid/Mid/High Mid/High, cut/boost +-15 dB; cuts are always safe for noise — reach for a low-mid cut for mud before a presence boost) -> Output Gain (-24..+24 dB) -> Limiter -> meter. The stereo output meter reads POST-LIMITER: what it shows is what leaves the plugin.
Limiter: ON by default, Ceiling -1.0 dBTP (true-peak, 4x-oversampled detector, 1.0 ms lookahead). "With the limiter on, turning Output up doesn't make the vocal louder past the ceiling — it just pushes harder into the limiter. If the LIM light is on a lot, the vocal is being held down: turn Output (or the EQ boost) down until the light only flickers on the loudest peaks."
Latency, honestly: 1024 samples ~ 21 ms (limiter off) / 1072 samples ~ 22 ms (limiter on) @ 48 kHz. The compressor adds no latency of its own; the limiter's lookahead is the +48 samples.
Makeup warning: makeup gain raises the leftover noise too — if the hiss comes back, raise Attenuation before Makeup. EQ top warning: boosting the top brings leftover hiss back up — raise Attenuation if it fizzes.
Formats unchanged: VST3 + standalone, used in Pro Tools 12 via PatchWork (no AAX). Manufacturer: Nu Legacy.

**v1.0.1 (Dec 6, 2026) — startup learning fix.** v1.0.0 did nothing on any
track that starts with silence or a fade-in: the noise tracker's opening
"settle" frames filled with the silent head, its noise estimates locked at
zero, and it never learned again — the whole file passed through untouched.
(Found by running Sonny's own Nov 29 phone video through v1.0.0: ~108 ms of
digital silence at the head was enough to trigger it.) v1.0.1 gates the
learning: a frame quieter than −80 dBFS RMS carries no noise information, so
silent frames no longer update the estimate and no longer count toward the
settle window — learning waits for real signal. Everything else is
unchanged; Duke re-ran all 8 bench checks (identical numbers) plus a new
silent-head startup test, and the same Nov 29 video, fed in exactly as it
came with the silent head intact, now engages on its own: the quiet gap's
floor drops from −48.2 to −52.4 dBFS while the loud singing stays within
0.3 dB. See Duke-Verification.md for the full v1.0.1 addendum.

**v1.0.0 (Dec 6, 2026)** — first build. VST3 + standalone (Linux); AAX
pending Avid SDK + PACE signing (see "Pro Tools / AAX" below).

Built by the NuWorld Inc. team: **Duke** (Sound) researched and specced it,
**Victor** (Design/coding) wrote the code. Modelled on the behaviour of the
UAD C-Suite C-Vox from the video you sent — *not* a copy of it. The C-Vox runs
CEDAR's proprietary algorithm on UAD hardware; NuVox is our own DSP, built in
that spirit: real-time vocal noise & ambience reduction, simple controls, no
fingerprint step. v1.0 was noise reduction only; v1.1.0 (above) grows it into the full chain at Sonny's direction.

---

## What it does

Put it **first in your vocal chain**. While you sing (or on a recorded vocal),
NuVox continuously pulls down:

- **Steady noise** — fan, air conditioning, fridge hum, computer, traffic.
- **Room ambience** — room tone, boxiness, the sound of an untreated room.

It is *not* a gate. A gate only mutes you when you stop singing; NuVox reduces
the noise floor **while you sing too**, so the noise stays down under your
voice. There is no "learn" or fingerprint step — it adapts to your room on
its own, moment to moment, like the C-Vox.

## The controls (that's all of them)

| Control | What it does |
|---|---|
| **Attenuation** | How hard it pulls the steady noise down. Start around 50. |
| **Ambience** | How much room sound / boxiness it removes. Start around 25. |
| **Noise / Room** | Noise = general background noise. Room = extra muscle on room tone and resonances in small rooms. |
| **Bypass** | On/off for A/B listening. |

The display shows your signal (grey) and the noise NuVox is tracking (gold).
Dial by ear: raise Attenuation until the fan disappears, then stop before
your voice starts to sound thin or choppy — pushed too far, any reducer
starts to sound gated. Same with Ambience.

## Honest numbers

- **Latency: 1024 samples — about 21 ms at 48 kHz** (about 23 ms at 44.1 kHz).
  NuVox looks one short FFT frame ahead to do its work. That's fine for
  mixing and for most tracking setups, but it is **not** the near-zero
  latency of the UAD hardware version. We're not going to pretend otherwise.
- Works mono or stereo, 44.1 kHz – 96 kHz.

## What's in this download

- **NuVox.vst3** — the plugin, VST3 format (Linux build).
- **NuVox standalone** — a small app version you can open without a DAW to
  hear it on a mic.
- **Source code** — the full JUCE / C++ project, so it can be rebuilt or
  extended any time.
- **Duke-Spec.md** — Duke's research and the pass/fail criteria.
- **Duke-Verification.md** — the test results against those criteria.

## How to install

**VST3 (Linux):** copy the `NuVox.vst3` folder into `~/.vst3/`, then rescan
plugins in your DAW.

**Windows / Mac:** the same source builds there (Visual Studio on Windows,
Xcode on Mac — Mac also produces the **AU** version for Logic). This download
was compiled on Linux, so the included binary is the Linux one; the Windows
and Mac binaries need a build on those systems — the project is ready for it.

## Pro Tools / AAX — read this part carefully

Pro Tools' own plugin format is **AAX**. Making a real AAX plugin requires
two things from Avid that are **not** free downloads:

1. **The Avid AAX SDK** — Avid gives it to registered developer partners.
2. **PACE signing** — an AAX plugin will not load in Pro Tools until it is
   digitally signed through PACE (iLok), which needs a PACE account/agreement.

Neither was available in this build environment, so **this download does not
contain an .aaxplugin, and we won't fake one.** The project is structured so
AAX is one step away: the moment the AAX SDK is in hand, configuring the same
project with `-DNUVOX_BUILD_AAX=ON` builds the AAX target, and then it goes
through PACE signing before Pro Tools will load it.

**Until then, to use NuVox inside Pro Tools today:** load the VST3 in a
wrapper/host that Pro Tools supports (for example a VST3-hosting insert
plugin), or use the standalone app on your input chain. In any VST3 or AU
host (Reaper, Ableton, Logic via AU on Mac, etc.) it loads directly.

## How it works (one paragraph, plain)

NuVox listens through a fast Fourier transform — it looks at your voice as
many narrow frequency bands, ~187 times a second. In each band it keeps a
running estimate of what the *room noise* sounds like (it only learns from
moments that look like noise, so your voice doesn't teach it wrong). Then it
turns each band down by exactly the amount that band is noise rather than
voice: loud voice harmonics pass nearly untouched, noise-only bands get
pulled down, and the gains are smoothed so there's no chirping or pumping.
Ambience adds extra reduction in the low-mid band where room sound lives.

## Build it yourself

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
# Duke's test harness:
./build/NuVoxTest_artefacts/Release/NuVoxTest   # (path varies by generator)
```

JUCE 8.0.4 is expected next to the project folder (../JUCE) or pass
`-DJUCE_DIR=/path/to/JUCE`.

## Version

v1.2.0 — Dec 9, 2026. Built for Sonny Boii Jr / NuWorld Inc. Not for sale or
publication — a tool for the house.
