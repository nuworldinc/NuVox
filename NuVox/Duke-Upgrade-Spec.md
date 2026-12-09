# Duke's Upgrade Spec — NuVox v1.1.0
### Phase 1 research + spec by Duke (Sound), NuWorld Inc. AI Team — Dec 7, 2026
### For: Victor (builds from this spec) · Sonny Boii Jr (approves the plain-language parts)
### Builds on: Duke-Spec.md (v1.0), Duke-Verification.md, Duke-Reverification--2026-12-07.md, and the current DSP in `cloud-build/NuVox/Source/NoiseReducer.h` (v1.0.1 + Dec 7 strength fix)

---

## 0. What Sonny asked for, in plain language

1. **Stronger on hiss and hum.** The current NuVox (v1.0.1 + Dec 7 fix) handles steady room noise, but hiss (the high, fizzy noise) and hum (the low electrical buzz from mains power) are still getting through on his vocals.
2. **The voice stays intact — that is the priority.** Every dB of extra strength in this spec is fenced in by a vocal-protection rule. If a setting ever forces a choice between "quieter" and "voice still sounds like Sonny," the voice wins.
3. **A compressor section inside the plugin**, after the noise reduction, so the cleaned vocal can be levelled in the same box.
4. **A full EQ system** (added Dec 7, minutes later) — cut *and* boost across the spectrum, after the compressor (§7).
5. **An output gain control with a level meter** (added Dec 7) — the very last thing in the chain, so Sonny sets the final level by eye and by ear (§8).
6. **A gate / expander section** (added Dec 7) — pushes the leftover noise down further in the pauses between phrases, gently (expander) or firmly (gate), placed *after* noise reduction and *before* the compressor (§5).

**Final chain for v1.1.0, confirmed in this spec:**
**input → hum notch comb → noise reduction (noise + room + hiss paths) → gate / expander → compressor → EQ → output gain → output meter → out.**

**Branding (user-confirmed Dec 7):** the plugin is **"NuVox by Nu Legacy"** — "by Nu Legacy" appears on the plugin face under the NuVox title *and* in the plugin's manufacturer/company fields (§9.1). **Final UI section order (user-confirmed Dec 7, supersedes every earlier working order): Noise Reduction (with Hum) → Gate/Expander → Compressor → EQ → Output (gain + stereo meter)** — the panel order and the audio chain order are the same order. The black-and-gold design mockup is **approved design direction** (Sonny has seen it and liked it) — §9 treats it as such.

This spec writes **no code**. It tells Victor exactly what to build, what numbers to hit, and how Duke will test it — including on Sonny's real vocal audio, not just test tones.

---

## 1. The reference video — what Duke could and could not get

**Video:** "Remove the Noise from a Voiceover? Does the C-Vox Plug In Work?" — https://www.youtube.com/watch?v=_WVqdFzfebU

**Stated plainly: Duke could NOT access the full video content.** No transcript, captions, or credible second-hand summary of the spoken content was retrievable through the available tools. What *was* verified, from the video's own published description (retrieved Dec 7, 2026):

> "Let's demo the UAD C-Vox noise removal plug in and see what it can do on a VO track. Let's talk about how it works and, possibly more importantly, the one major drawback of the method used by all the noise removal software programs out there."

So the video's own framing confirms two things: (1) it demos C-Vox on a voiceover track and explains how it works, and (2) it names **one major drawback shared by the method used by all noise-removal software** — but the description does **not** name what that drawback is, and Duke will not pretend to quote the video on a point he could not hear.

**What the drawback is, from the documented method (not from the video):** C-Vox is CEDAR-based adaptive spectral noise suppression — the same family as NuVox's own design (per-bin noise estimation + spectral subtraction/suppression). The well-documented, fundamental drawback of that method, in the signal-processing literature and in every serious review of this class of tool, is the **noise-reduction / voice-damage trade-off**:

- Noise and voice **overlap in frequency** — hiss lives in the same 4–10 kHz region as sibilance and vocal air; breath and consonant detail sit close to the noise floor. No spectral method can perfectly tell them apart bin-by-bin.
- Push subtraction harder and two things happen: (a) **speech distortion** — parts of the voice get eaten, sounding thin, watery, underwater or metallic; and (b) **musical noise** — random isolated spectral peaks survive subtraction frame-to-frame and are heard as short, tinkling, chirping tones, which listeners often find *worse* than the steady hiss that was removed.
- This is exactly the wall the Dec 7 fix already hit: raising over-subtraction from 3.5 to 4.0/5.0 was tried and **rejected because it broke the ±2 dB voice-harmonic bar**. That measurement is the drawback, measured on our own code.

**Design consequence for v1.1.0:** strength must come from *being smarter about where and when we subtract* (dedicated hum path, hiss-band targeting, voice-activity gating of the extra depth), **not** from turning the global over-subtraction up. Every mechanism in §2–§4 follows from that. If Sonny later gets Duke a transcript or a timestamped quote from the video naming a different drawback, this section gets revised — until then the spec proceeds on the documented CEDAR/spectral-method trade-off above, and says so honestly.

---

## 2. (a) Stronger hiss reduction

### The problem, technically
Hiss is broadband, roughly flat-to-rising with frequency, and most audible in **pauses** and in the **6–16 kHz** band where there is little vocal energy except sibilance ("s", "f", "sh") and air. The current design applies one over-subtraction factor (3.5), one noise-path floor (−36 dB) and one voice-protection law to *all* bands equally — so the hiss band is limited by rules tuned to protect the midrange voice. That is why hiss survives: we are being careful in a band where, *most of the time*, there is little voice to protect.

### Design: a dedicated HF (hiss) path inside `applyGains()`
Add a **third gain path** in `NoiseReducer::applyGains()`, alongside the existing noise path (A) and room path (B). Call it path H. Victor: implement it the same way as the room path — its own `subGain()` call, its own floor and over-subtraction, combined multiplicatively, with its depth driven by the existing **Attenuation** knob (no new knob for hiss — the strength lives under the existing knob).

- **Band definition:** full weight from **6 kHz to Nyquist**, with a smooth (log-frequency, 1-octave) ramp-in from **3 kHz to 6 kHz**, reusing the same ramp style as `bandWeight()`. Below 3 kHz path H weight = 0.
- **Higher over-subtraction in-band:** `overH = 5.0` (vs 3.5 broadband) — *only* inside the hiss band, *only* when the bin is not voice-active (see §4 — the voice-activity gate is what makes 5.0 safe here when it was not safe globally).
- **Deeper floor in-band:** `floorH = −48 dB` (vs −36 dB broadband), applied in pauses / non-voice-active frames.
- **Hiss-specific tracking:** add a slow HF noise tracker analogous to `broadbandFloor`: the 20th-percentile bin magnitude computed **only over bins ≥ 6 kHz**, minimum-statistics (fall rate 0.10, rise rate 0.002, audible frames only — the v1.0.1 silent-frame gate applies unchanged). Path H subtracts against `max(per-bin estimate, 0.85 × hfFloor × bias)`, with the same SNR fade-out of the floor term already used for the broadband floor (`wFloor` law, centre SNR 4). Hiss is steadier than room noise, so this tracker is reliable; it stops path H from going to sleep on material whose loud midrange trained the per-bin estimates elsewhere (the Dec 7 root cause, HF edition).
- **Sibilance guard (mandatory, part of §4 but stated here because it bounds path H):** when a bin ≥ 6 kHz is voice-active (local SNR > 8 against the HF tracker, or the harmonic-rescue condition in §4 fires), path H's extra depth collapses to the broadband path's behaviour — over-subtraction effectively 3.5, floor effectively −36 dB. Sibilants are short and loud in exactly this band; unguarded, path H *will* dull them, and dull "s" sounds are the first thing a listener notices.

### Target numbers (hiss)
| Measure | Bar |
|---|---|
| HF band (6–16 kHz) energy in **noise-only pauses**, Attenuation 70, hiss bench (§10) | **≥ 18 dB reduction** (v1.0.1-class broadband behaviour measured ~11–20 dB overall; path H must beat the broadband-only number *in its own band* by ≥ 4 dB on the same signal) |
| HF band in pauses, Attenuation 100 | **≥ 24 dB reduction** |
| Sibilance preservation (§10, criterion H2) | sibilant-band (5–10 kHz) energy during sibilant bursts within **±2 dB** of unprocessed, Attenuation 70 |
| Musical noise (§10, criterion H3) | no isolated tonal peaks in pauses rising **> 6 dB** above the surrounding residual floor in any 100 ms window |

---

## 3. (b) Dedicated hum removal

### The problem, technically — and why the FFT alone cannot do it
Mains hum is a **tone stack**: a fundamental at 60 Hz (North America) or 50 Hz (most of the rest of the world) plus harmonics at exact multiples (120, 180, 240, 300 Hz …). NuVox's FFT is 1024 points: at 48 kHz one bin is **46.875 Hz wide**. The 60 Hz fundamental sits between bin 1 (46.9 Hz) and bin 2 (93.8 Hz) and smears across both; 50 Hz is worse. **Spectral subtraction at this resolution cannot notch hum without also notching the low voice** (male vocal fundamentals live at 85–180 Hz, right on top of the first harmonics). This is a real architectural limit of the current code, not a tuning problem — so hum gets its own stage.

### Design: time-domain notch comb, BEFORE the FFT stage
Victor: add a per-channel **IIR notch comb** in `NoiseReducer::processSample()`, applied to the input *before* it enters `hopBuf`/the STFT, and bypassed sample-exact when hum removal is off or depth is 0.

- **Structure:** a cascade of second-order IIR notch biquads (RBJ notch, Q set for a −3 dB bandwidth of ≈ 4 Hz at the fundamental, widening proportionally per harmonic — i.e. constant-Q ≈ f/4 per notch, capped so the 10th harmonic's notch is ≤ 40 Hz wide). Narrow is the whole point: a 4 Hz hole at 60 Hz removes hum and touches almost no voice.
- **Harmonics:** notch the fundamental plus harmonics **up to 1 kHz** — that is **16 harmonics at 60 Hz** (60…960 Hz) and **20 at 50 Hz** (50…1000 Hz). Above 1 kHz hum harmonic energy is normally negligible and the notches would start costing voice harmonics for nothing. If measurement on Sonny's real material (§10) shows audible hum partials above 1 kHz, extend to 2 kHz in a patch — do not pre-extend.
- **50 / 60 selection:** a three-way control — **60 Hz / 50 Hz / Auto**.
  - *Auto-detect (default):* during the first ≈ 1 second of audible signal (and re-checked every ≈ 5 s on noise-dominated frames), compare tracked energy in narrow bands around 50 Hz and 60 Hz (Goertzel or two dedicated one-pole bandpass trackers on the time-domain input — cheap, no extra FFT needed). Pick the fundamental whose band energy is ≥ 6 dB above the other; if neither clears the other by 6 dB, pick the stronger one anyway once it is ≥ −60 dBFS; if both are below −60 dBFS, engage neither comb (no hum worth notching). Lock the choice while voice is active; only re-decide in noise-dominated frames, so a low sung note near 50/60 Hz cannot flip the detector mid-take.
  - *Manual override* always wins over Auto. Sonny records in the US — if Auto ever misbehaves, 60 Hz manual is the known-good setting, and the UI must say so in plain text.
- **Adaptive depth:** notch depth is fixed by the biquad design (≈ −40 dB at centre frequency); what adapts is *engagement* — in Auto, a harmonic notch only engages if that harmonic's tracked energy exceeds the local noise estimate by ≥ 6 dB. Disengaged notches are true bypasses for that biquad. This stops 16–20 permanent holes being punched in the voice's low range when the hum is only present at the first few harmonics (the common case).

### Control: its own switch, NOT folded into Attenuation — Duke's recommendation
**Add one dedicated control: `Hum: Off / Auto / 60 / 50`** (a 4-state selector; APVTS choice parameter `humMode`, default **Auto**).

Why not fold it into Attenuation: (1) hum is either present at a known frequency or it isn't — it has nothing to do with how much broadband reduction the user dialled in, and tying them together means a user who wants gentle noise reduction keeps his hum; (2) the failure modes are different — if hum removal ever eats a low note, Sonny must be able to kill *just that* without giving up all noise reduction; (3) C-Vox's simplicity is preserved: this is one clearly-labelled selector, not a new knob to tune by ear. Attenuation keeps meaning "steady noise," Ambience keeps meaning "room," Hum means "electrical buzz." One job per control.

### Target numbers (hum)
Measured on the §10 hum bench (60 Hz fundamental at −30 dBFS + harmonics falling 6 dB per harmonic, plus voice-like signal), Hum = 60 (and repeated with Hum = Auto):

| Measure | Bar |
|---|---|
| Reduction at 60 Hz fundamental, noise-only passage | **≥ 30 dB** |
| Reduction at each harmonic 120–600 Hz | **≥ 25 dB** |
| Reduction at harmonics 660–960 Hz (where engaged) | **≥ 20 dB** |
| Collateral: voice harmonic at 100 Hz and 200 Hz (deliberately *between/near* hum harmonics), voice-active passage | within **±1.5 dB** of unprocessed |
| Collateral: broadband noise-only passage level, hum off vs on, hum-free signal | change **≤ 0.5 dB** (the comb must not act as a general low-cut) |
| Auto-detect: 60 Hz hum bench / 50 Hz hum bench | correct fundamental chosen within **1 s** of audible signal, on both benches |
| 50 Hz set: same bars, transposed (fundamental ≥ 30 dB, harmonics ≥ 25 dB to 600 Hz) | as above |

---

## 4. (c) Vocal protection at higher strength

This section is the fence around §2 and §3. All mechanisms are implementable inside the existing `NoiseReducer.h` architecture (per-bin gains in `applyGains()`, existing `protect` lambda, existing smoothing stages). Victor: none of these need a new FFT, a new buffer, or a latency change.

1. **Per-band voice-activity gating of gain floors (the core mechanism).** Today the floors (−36 / −40 dB) are constants. Make the *effective* floor per bin a function of that bin's SNR against its noise estimate:
   - SNR ≤ 1 (noise-dominated): full depth allowed — floor as specified per path (−36 broadband / −40 room / −48 hiss).
   - SNR 1 → 8: floor rises smoothly (log-SNR interpolation, same shape as the existing `protect` ramp) toward the voice-safe floor.
   - SNR ≥ 8 (voice-active): effective floor **−18 dB** regardless of path. A bin the voice owns can never be pulled down more than 18 dB by any combination of paths. This replaces the current single `protect` blend as the primary guard (keep the blend too — see 3).
   Rationale: pauses get the new strength; the voice mathematically cannot.
2. **Oversubtraction caps on voice-active bands.** Effective over-subtraction per bin: `over_eff = over_path × (1 − voiceWeight) + 1.0 × voiceWeight`, where `voiceWeight` is the same log-SNR ramp (0 at SNR ≤ 3, 1 at SNR ≥ 8). At full voice activity every path degrades to plain 1.0× subtraction — the gentlest form of the method — no matter what the knobs say.
3. **Keep and keep separate: the existing protection blend + hard rescue.** The Dec 7 law stays as-is (blend 0.60 across SNR 3–8, extra 0.6 rescue above SNR 16). It operates *after* mechanisms 1–2. Do not "simplify" by merging them: the Dec 7 re-verification passed the ±2 dB harmonic bar by **0.04 dB** (−1.96 dB measured). That margin is too thin to refactor casually. Layer, don't replace.
4. **Harmonic preservation (comb-aware protection).** A sung voice is a harmonic series: if bin *b* is a strong voice harmonic, its neighbours at ±f0 are probably voice too, even if one of them momentarily measures low SNR (vibrato, FFT scalloping). Implement: compute the frame's peak magnitude in 80–400 Hz as the presumed f0 bin; bins within ±1 bin of an integer multiple of f0 (up to 4 kHz) get their `voiceWeight` raised to at least 0.5 when the f0 bin's SNR > 8. Cheap approximation, no pitch tracker required; if Victor finds it fiddly, a simpler acceptable substitute is widening the frequency-smoothing kernel for the *protection* signal only (not the gain) from 3 to 5 bins. One of the two must ship — scalloped harmonics are how the current build got to −1.96 dB.
5. **Gain smoothing — tighten the release, keep the attack.** Current temporal smoothing: attack coeff 0.40, release 0.08 per hop (hop = 256 samples ≈ 5.3 ms at 48 kHz). With deeper floors, fast gain *recovery* between syllables is what pumps and chirps. Change release coeff to **0.05** (≈ 100 ms effective recovery) for bins below 3 kHz and for path-H-affected bins; keep 0.08 in the 3–6 kHz ramp band; attack stays 0.40 everywhere (slow attack is what causes over-gating/dropouts — criterion 4 in the original spec). Frequency smoothing stays 3-bin on the final gain; add a **gain-rate limiter**: no bin's smoothed gain may move more than **6 dB per hop** in either direction. This is the direct anti-musical-noise measure: musical noise *is* fast, isolated gain movement.
6. **A hard global limit, stated honestly.** Attenuation 100 does **not** mean "silence the room." With the fences above, the honest ceiling is: ≈ 24 dB of hiss reduction in pauses, ≈ 20 dB broadband in pauses, voice harmonics held within ±2 dB. **Beyond roughly 25–30 dB of broadband reduction, no setting of this architecture keeps the voice intact** — the estimate error and the voice occupy the same bins, and further "strength" is just voice removal with extra steps (this is the §1 drawback, quantified for our code: global over-subtraction 4.0 already failed the voice bar in Dec 7 testing). If Sonny ever needs more than that on a specific take, the answer is an offline repair tool on that take, not a stronger real-time knob — and Duke will say so rather than ship a control that lies.

---

## 5. (d) Gate / Expander section — downward dynamics, after NR, before the compressor

### 5.1 Placement: AFTER hum + noise reduction, BEFORE the compressor — decided, with the argument stated
The textbook spot for a gate is "early in the chain," and this placement honours that — *early among the dynamics*, not first in the box. Final order at the front of the chain:

**input → hum comb (§3) → NoiseReducer (§2/§4) → GATE / EXPANDER (§5) → compressor (§6) → …**

The alternative — gate first, before the spectral reducer — loses, for two reasons:

1. **A gate in front starves the noise tracker.** NuVox's reducer learns the room from exactly the material a gate throws away: the pauses. Gate first and the tracker sees chopped, gated noise — its estimates decay or lock onto the gate's leftovers, and the Dec 7 lesson (a tracker trained on the wrong material silently does nothing) repeats in a new costume. NR first keeps the tracker fed with honest, continuous room tone for the whole take.
2. **NR first makes the gate's job easy and safe.** After NR, the floor in a pause is already ~15–20 dB lower, so the *gap* between "quietest real word ending" and "leftover noise" is wide. The gate/expander threshold can sit in that wide gap — lower, gentler, and far less likely to clip a soft word start or tail than a gate fighting the raw room, which would need a higher threshold and a harder action to do the same job. This is the vocal-protection argument, and it wins over textbook order.

Two supporting points: the **hum comb runs before the gate**, so a 60 Hz buzz can never hold the gate open by itself; and the gate runs **before the compressor**, so the comp's makeup gain and release (§6.3) never raise gated pauses back up — the comp only ever sees what the gate let through. One interaction, stated honestly: NR's residual noise is not perfectly steady (it breathes slightly), so the threshold must not chase the last dB of residue — the defaults in §5.2 sit a few dB above the expected post-NR floor, and the hysteresis in §5.2 absorbs the wobble.

### 5.2 Design: ONE combined section, mode switch, shared controls (Victor)
**Duke's recommendation: one "Gate / Expander" section with a mode toggle — not two separate sections.** A gate and a downward expander are the same machine (a level detector driving gain down when the signal falls under a threshold) with two different gain laws. Two sections would double the knobs, invite both being on at once (a classic way to chop a vocal to pieces), and break the by-ear simplicity rule. One section, one detector, one gain path; the mode switch picks the law.

- **Detector:** time-domain, per channel (matching the rest of the box), smoothed level (peak-rectified, ≈ 5 ms smoothing), fed from the post-NR signal. **Built-in hysteresis: the gate closes at Threshold − 3 dB** (opens at Threshold) — fixed, not a knob; this is what stops chatter on a signal hovering at the threshold.
- **Gate law:** below the close-threshold, gain falls to the **Range** floor (maximum attenuation) at the Release rate, once the Hold time expires.
- **Expander law (downward expansion):** below threshold, gain reduction grows proportionally — `GR = (Ratio − 1) × (Threshold − Level)` in dB of extra loss (Ratio 2:1 ⇒ every 1 dB further below threshold costs 1 extra dB). The Range value caps it as a safety net.
- **Gain smoothing:** gain is computed by an attack/hold/release state machine and smoothed per-sample; no gain step may be instantaneous (zipper = §10 fail, criterion G4/E5-style bar applies).

| Control | APVTS ID | Range | Default | Notes |
|---|---|---|---|---|
| Section on/off | `gateOn` | off/on | **off** | Off = sample-exact bypass (criterion G3). Existing sounds change only when Sonny turns it on. |
| Mode | `gateMode` | Expander / Gate | **Expander** | The gentle law is the default — see §5.3. |
| Threshold | `gateThreshold` | −70 … −10 dBFS | **−45 dBFS** | Set for the *post-NR* floor (§5.1). README must say: "If it clips word endings, LOWER the threshold first." |
| Depth — one knob, dual meaning | `gateDepthGate` / `gateDepthExp` | Gate mode: Range 0 … 60 dB · Expander mode: Ratio 1.0 … 4.0 : 1 | Gate: **30 dB** · Expander: **2.0 : 1** | One physical knob in the UI; its label/value readout switches with Mode ("Range −30 dB" / "Ratio 2.0:1"). Two stored parameters, only the active mode's is read — both must save/restore. |
| Attack | `gateAttack` | 0.01 … 10 ms | **0.1 ms** | Deliberately near-instant — see §5.3. |
| Hold | `gateHold` | 0 … 500 ms | **200 ms** | How long the gate stays fully open after the signal drops below threshold. The word-ending protector — see §5.3. |
| Release | `gateRelease` | 20 … 1000 ms | **150 ms** | How smoothly gain falls once Hold expires. |

### 5.3 Vocal protection: how this section avoids clipping words
This is the section Sonny will judge by ear, so the protections are concrete:

- **Word starts:** Attack is 0.1 ms by default — the gate is fully open within a fraction of a consonant. There is **no lookahead** (latency stays 1024 samples), so the honest limit is stated: at the slowest attack settings a very quiet, very fast onset could lose its first millisecond or two — the default exists precisely so that never happens, and criterion G5 *measures* onset survival on a real vocal instead of trusting this paragraph.
- **Word endings and the gaps inside a phrase:** **Hold 200 ms** bridges the natural gaps *within* a phrase (between syllables and short words, typically 50–150 ms), so the section only ever acts in genuine pauses between phrases. Release 150 ms then fades the floor down instead of dropping it — no audible "thunk" shut.
- **Soft tails:** hysteresis (close 3 dB below open) plus the post-NR threshold placement (§5.1) means a decaying word tail crosses one clean boundary once, instead of fluttering the gate open and shut.
- **Why Expander is the default mode:** a hard gate is all-or-nothing — under the threshold, everything drops by the full Range, which is exactly what makes cheap gates sound choppy and unnatural on singing. Downward expansion is proportional: a phrase tail 5 dB under threshold at 2:1 loses only 5 extra dB; a true pause 20 dB under loses 20 — the noise gets pushed down *most where there is least voice*, and the transition through the threshold region is gradual instead of a cliff. For a singer setting by ear, Expander at 2:1, Threshold −45, Hold 200 ms is the "the room just got quieter" setting; Gate mode is there for voiceover/spoken takes where a firm shut is actually wanted. The README prints exactly that guidance.

---

## 6. (e) Compressor section

### Position in the chain: AFTER noise reduction and the gate/expander (§5) — confirmed, with one guard (§6.3)
Chain per channel: **input → hum notch comb (§3) → NoiseReducer (STFT: noise + room + hiss paths) → gate / expander (§5) → compressor → EQ (§7) → output gain (§8) → output.** (Bypass bypasses everything, as now.) The compressor sits after noise reduction and *before* EQ — see §7.1 for why that order was confirmed over EQ-before-comp.

Why NR first — this is also how C-Vox is meant to be used ("clean the signal *before* EQ, compression and other effects"): a compressor turns *up* whatever is under the voice when it applies makeup gain and when its gain recovers in pauses. Compress first and you raise the hiss and hum into the reducer, make the noise floor pump with the compressor's release, and hand the noise tracker a moving target. Reduce first and the compressor works on an already-clean, steadier signal.

### 6.1 Design (Victor)
Feed-forward, soft-knee, time-domain, one detector per channel (channels processed independently, matching the existing per-channel `NoiseReducer` array — no stereo linking in v1.1.0; note it as a known limitation, Sonny's vocal is effectively dual-mono in his current use).

- Gain computer: `GR = (threshold − level) × (1 − 1/ratio)` in dB, applied above threshold, soft knee **6 dB**.
- Detector: peak-rectified with the attack/release ballistics below (a one-pole smoother on the rectified signal, attack coeff on rise, release on fall — standard).
- All gain changes smoothed per-sample; **zero zipper noise** is a pass/fail item (§10).
- Latency: the compressor adds **0 samples** of latency (no lookahead in v1.1.0). Reported latency stays 1024 samples. State this in the README — honesty rule unchanged.

### 6.2 Controls to expose
One master toggle + five knobs. APVTS IDs and defaults:

| Control | APVTS ID | Range | Default | Notes |
|---|---|---|---|---|
| Comp on/off | `compOn` | off/on | **off** | v1.1.0 must not change anyone's existing sound until Sonny turns this on. When off, the comp stage is sample-exact bypass. |
| Threshold | `compThreshold` | −48 … 0 dBFS | **−18 dB** | |
| Ratio | `compRatio` | 1.0 … 10.0 : 1 | **3.0 : 1** | Gentle vocal levelling, not limiting. |
| Attack | `compAttack` | 0.1 … 100 ms | **10 ms** | Fast enough for peaks, slow enough not to shave consonant transients. |
| Release | `compRelease` | 10 … 1000 ms | **100 ms** | |
| Makeup Gain | `compMakeup` | 0 … +24 dB | **0 dB** | **Manual only — no auto-makeup in v1.1.0** (see §6.3). |

Sensible vocal starting preset (ship as the default state when Comp is first enabled, and print it in the README): Threshold −18 dB, Ratio 3:1, Attack 10 ms, Release 100 ms, Makeup +3 dB *suggested in text only* — the parameter itself still defaults to 0; Sonny sets it by ear.

### 6.3 The makeup-gain / noise-floor interaction — addressed, not waved at
Makeup gain is a static gain: it raises the voice **and the residual noise floor by the same dB**. Release recovery does the same thing dynamically in pauses. Three guards, all mandatory:

1. **Order is the first guard:** because NR runs first, the floor being raised has already been reduced by up to ~20 dB. +6 dB of makeup on a floor that's 20 dB down still leaves the pause 14 dB cleaner than the raw take. The §10 criteria measure the *end-to-end* result, comp included, so this claim is tested, not asserted.
2. **Makeup cap tied to measured reduction — no.** Duke considered auto-limiting makeup to the NR depth and rejects it: it makes the knob's behaviour unpredictable. Instead: **manual makeup, default 0, and a UI warning line** (§9) that appears when Makeup > 0 and Attenuation < 30 reading "Makeup gain raises the leftover noise too — if the hiss comes back, raise Attenuation before Makeup." Plain language, in the user's face at the moment it matters.
3. **Pause-gain freeze (the real fix — now the second line of defence, behind the §5 gate/expander, which already pushes pauses down before the comp sees them; the freeze stays because Gate/Expander defaults to off and the comp must still behave when it is off):** while the compressor's detector level is below **Threshold − 12 dB** (i.e. deep in a pause, well under the voice), the compressor's *gain recovery freezes* — gain reduction holds at its last value instead of releasing back toward 0 dB (and makeup still applies, but the *dynamic* pumping-up of the floor in pauses stops). Recovery resumes normally the moment the detector rises above that line. This is a hold-style release, standard in vocal comps, and it is what stops the classic "hiss breathes up between phrases" failure. Victor: implement as a conditional on the release branch only; attack and in-voice release behaviour unchanged.

---

## 7. (f) EQ system — the third processing section

### 7.1 Chain order: noise reduction → gate/expander → compressor → EQ — CONFIRMED
Victor: build it in exactly this order. Reasoning, briefly:

- **NR before everything** is already settled (§6): EQ or comp first would boost the noise into the reducer and make its tracker chase a moving target.
- **Compressor before EQ** (the working assumption) is the right call for a *vocal* chain in one box: the comp levels the cleaned voice on its natural tone, then EQ shapes a signal whose level is already steady — so EQ boosts don't push occasional peaks back over the comp threshold (there is no second comp after the EQ to catch them, and Sonny sets EQ by ear against a stable level). The reverse order (EQ → comp) is a legitimate studio choice when EQ is being used to *drive* the comp, but that is an engineer's trick, not a by-ear vocal workflow, and it makes every EQ tweak change the compression — two moving parts where Sonny asked for one of each.
- **The accepted cost, stated plainly:** an EQ boost after NR can re-raise hiss in the boosted band (a +6 dB high-shelf boost raises whatever hiss survived NR by 6 dB in that band), and an EQ boost after the comp is not re-compressed, so a big boost can push peaks toward clipping — the output meter (§8) is the guard there, and the hiss interaction is handled in §7.4, not hidden.

### 7.2 Design: 5-band parametric EQ (Victor)
Time-domain biquad cascade (RBJ cookbook coefficients), one cascade per channel, **after** the compressor, **before** output gain. Standard `juce::dsp::StateVariableTPTFilter` or direct-form biquads are both fine; coefficients must be smoothed/recalculated on parameter change without clicks (zipper noise is a §10 fail, criterion E5). EQ adds **0 samples** of latency.

**Band count and names (user-confirmed Dec 7): exactly 5 bands, named Low, Low Mid, Mid, High Mid, High** — Low is the low shelf, High is the high shelf, and Low Mid / Mid / High Mid are the three peaking bands, as tabled below. These names are the UI labels, the README labels, and the names Duke's §10 criteria use. (This confirms Duke's recommendation:) 5 bands.** That is what the approved design mockup shows (LOW / LOW MID / MID / HIGH MID / HIGH), it covers a vocal end-to-end, and it is the most Sonny can drive by ear without the panel turning into an engineering console. Not 3 (no separate boxiness and presence control), not 7+ (clutter, overlapping bands, decision fatigue).

| Band | Type | Default freq | Freq range | Gain range | Default Q | Q range | Vocal job (plain language for the UI tooltip/README) |
|---|---|---|---|---|---|---|---|
| 1 — **Low** | Low shelf | 100 Hz | 40–400 Hz | −15 … +15 dB | — (shelf slope fixed, S ≈ 0.7) | — | Warmth and body; cut to remove rumble/thump that survived NR |
| 2 — **Low Mid** | Peaking | 300 Hz | 100–800 Hz | −15 … +15 dB | 1.0 | 0.5–4.0 | Boxiness/mud lives here — the classic vocal cut |
| 3 — **Mid** | Peaking | 1 kHz | 400 Hz–2.5 kHz | −15 … +15 dB | 1.0 | 0.5–4.0 | Body and forwardness of the voice |
| 4 — **High Mid** | Peaking | 4 kHz | 1.5–8 kHz | −15 … +15 dB | 1.0 | 0.5–4.0 | Presence and clarity — where the words cut through |
| 5 — **High** | High shelf | 10 kHz | 4–16 kHz | −15 … +15 dB | — (shelf slope fixed, S ≈ 0.7) | — | Air and sparkle; also the hiss-danger band — see §7.4 |

- **All gains default to 0 dB, all frequencies/Q at the defaults above: the EQ as shipped changes nothing until Sonny turns a knob.**
- **Per-band controls:** each band exposes Frequency, Gain, Q (peaking bands) / Frequency, Gain (shelves). APVTS IDs: `eqBand1Freq`, `eqBand1Gain`, … `eqBand5Freq`, `eqBand5Gain`, with `eqBandNQ` for bands 2–4 only.
- **Per-band enable:** each band has an on/off (`eqBand1On` … `eqBand5On`, default **on** — a band at 0 dB gain is audibly off anyway; the switch exists so Sonny can A/B one band's move without losing its settings).
- **Overall EQ bypass:** `eqOn` (default **on**). When off, the whole EQ cascade is sample-exact bypass regardless of knob positions (criterion E4). This is separate from the plugin's master Bypass, which still bypasses *everything*.

### 7.3 Keeping it musical, not a console
The mockup's EQ panel shows **five gain knobs** — that is the primary interface, and it is deliberate. Frequency and Q are real parameters (host automation sees all of them), but in the editor they live as **small secondary knobs under each band's gain knob** (Freq above Q, mini-knob size), so the eye lands on the five gains first. If panel space forces a choice, Victor keeps all 13 knobs visible at the smaller size rather than hiding Freq/Q behind a second page — Sonny should never have to hunt for a control that exists. The EQ curve display (§9) shows the combined response and is display-only in v1.1.0 — no drag-the-curve editing (that's a v1.2 conversation; do not build it now).

### 7.4 The EQ ↔ noise interaction — how the design handles it
1. **High-shelf / high-mid boost re-raises hiss.** Handled by order + honesty, not by a hidden limiter: NR has already taken the hiss down up to ~24 dB in pauses (§2) *before* the EQ sees it, so a musically sane boost (+2…+6 dB) still leaves the pause far cleaner than the raw take. A warning line in the EQ section (§9), same style as the §6.3 makeup warning, appears when Band 5 gain > +3 dB **or** Band 4 gain > +6 dB while Attenuation < 30: "Boosting the top brings leftover hiss back up — raise Attenuation if it fizzes." End-to-end behaviour is measured by criterion E6.
2. **Low-shelf boost re-raises hum/rumble residue** — same logic, smaller risk because the hum comb (§3) removes hum by 25–30+ dB before the EQ; no separate warning, but criterion E6 measures the low band too.
3. **EQ cuts are always safe** with respect to noise (a cut only ever helps NR) — worth one line in the README so Sonny reaches for a low-mid cut for mud before a presence boost for clarity.

---

## 8. (g) Output gain + output level meter — the end of the chain

### 8.1 Chain position: confirmed LAST
**… → EQ (§7) → output gain → output meter → out.** Nothing processes after the output gain. The meter reads *post*-output-gain, so what Sonny sees is exactly what the DAW receives — if the meter says it's clipping, it is clipping, and turning Output down fixes it. A meter placed before the last gain stage would be lying at exactly the moment it matters.

### 8.2 Output gain (Victor)
| Control | APVTS ID | Range | Default |
|---|---|---|---|
| Output Gain | `outputGain` | **−24 … +24 dB** | **0 dB (unity)** |

- Applied per-sample in the time domain after the EQ cascade, gain smoothed on change (≥ 5 ms ramp) — no zipper/clicks (criterion O3).
- At 0 dB the stage must be **sample-exact transparent** (multiply by exactly 1.0f or a true bypass path — criterion O1).
- **The interaction, stated plainly (and printed in the UI/README):** output gain raises *everything* that is left — the voice, the compressor's makeup, the EQ boosts, **and any hiss, hum or room that survived the earlier stages, by the same number of dB.** It is a set-by-ear final-level control, not a cleanup control: if turning it up brings the fizz back, the fix is more Attenuation earlier in the chain, not less output. Duke considered a noise-aware auto-trim and rejects it — the last knob in the box must do exactly what its label says.

### 8.3 Output level meter (Victor)
- **Stereo**, two vertical bars (L/R), reading the **final processed signal after output gain**, in the editor via the usual lock-free level handoff from `processBlock` (atomic floats / a small FIFO — no allocations, no locks on the audio thread).
- **Ballistics:** bar shows short-term peak with fast attack and ≈ 300 ms release falloff; scale **−60 … +3 dBFS**, with 0 dBFS marked in red at the top.
- **Peak-hold indication:** a hold line per channel showing the highest peak of the last ≈ 2 s, plus a **clip indicator** that latches red on any sample ≥ 0 dBFS and stays lit until clicked (or until 3 s pass — Victor's choice, but it must latch, not blink-and-miss).
- Meter is display-only: it must not affect the audio path in any way, at any setting (criterion O2 tests the numbers, and C2/O1-style bypass checks cover non-interference).

---

## 9. (h) UI layout — follow the design mockup

**Design reference (APPROVED — Sonny has seen this mockup and liked it; it is the design direction for the built UI, not a suggestion):** `~/workspace/your_files/pro-tools-plugin/upgrade-v1.1.0/nuvox-v1.1-design-mockup.webp` — the black-and-gold mockup saved Dec 7. Victor matches the built UI's **layout and look** to that approved mockup: side-by-side sections in chain order (Noise Reduction | Gate/Expander | Compressor | EQ | Output) divided by thin gold rules, gold rotary knobs on black, gold section headings, Bypass top-right, the existing spectrum display carried into the panel design, and the hum control inside the Noise Reduction section. The mockup is a *design direction*, not a pixel spec — and two things in it must **NOT** be copied literally: its footer says "v1.2.0 · LATENCY 1.2ms," which is wrong for this build (footer must read **v1.1.0** and the honest latency, **1024 samples ≈ 21 ms @ 48 kHz** — the §10 latency rule has not changed), and its hum control shows only 50/60 buttons, whereas §3 requires the full `[ Off | Auto | 60 Hz | 50 Hz ]` selector.

Keep the approved v1.0.1 look's DNA (dark background `#14161a`, panel `#1e2229`, grey input curve / gold noise curve in the display) — the mockup is that same black-and-gold family, widened. The current window is 520 × 360; v1.1.0 goes **wide, not tall: ≈ 1150 × 560**, laid out left → right in chain order, so the panel reads the way the audio flows. The layout is **modular columns** — each section is a same-style column separated by a gold rule — so a future section can be inserted in chain position without redesigning the panel (the Gate/Expander column below was added exactly that way, after the mockup was drawn):

### 9.1 Branding — "NuVox by Nu Legacy" (Victor: implement BOTH places)
1. **On the plugin face:** the title reads **NuVox**, with **"by Nu Legacy"** directly under it — smaller, muted gold, same serif/gold family as the mockup's title treatment, centred under the title (or under the title at the left of the title bar if Victor's layout centres the title — either way it sits *under the NuVox title*, never beside it, never in a footer). It must be legible in a screenshot at normal plugin size.
2. **In the plugin's manufacturer/company fields, everywhere JUCE exposes them:** company/manufacturer name = **Nu Legacy** — i.e. the CMake/JUCE project fields (`COMPANY_NAME` / JucePlugin manufacturer name and the company name used in the VST3/standalone metadata), so hosts, the standalone window's About/metadata, and installer/file properties all report manufacturer **Nu Legacy** and product **NuVox**. Do **not** change the plugin's name field (stays "NuVox"), its plugin code, or its bundle/parameter IDs — branding fields only, so existing sessions and Sonny's current install recognise v1.1.0 as the same plugin upgraded, not a stranger.

1. **Title bar** — "NuVox" with "by Nu Legacy" under it (§9.1) + master **Bypass** button top-right (as in the mockup). Version string "v1.1.0" small and muted at the title bar's right / footer — a screenshot must always show which build Sonny is testing.
2. **Section 1 — NOISE REDUCTION (left):** Attenuation and Ambience knobs (large, as now), Noise/Room toggle under them, the spectrum display (grey = vocal + room, gold = tracked noise, as now) at the top of the section or spanning the title area as Victor finds cleanest against the mockup, and the **Hum selector at the bottom of this section**: `[ Off | Auto | 60 Hz | 50 Hz ]`, labelled "Hum," with small muted help text "US mains = 60 Hz · Auto is fine." Default: **Auto**.
3. **Section 2 — GATE / EXPANDER (new column between Noise Reduction and Compressor, same black-and-gold style):** section label + **on/off** toggle and an **Expander / Gate** mode toggle in the header; **Threshold** and **Depth** as the two primary (medium) knobs, **Attack / Hold / Release** as three mini-knobs under them (same primary/secondary hierarchy as the EQ, §7.3). The Depth knob's value box reads "Range −30 dB" in Gate mode and "Ratio 2.0:1" in Expander mode — the readout must switch with the mode, so Sonny always sees which law he is turning. A slim **gate gain-reduction meter** at the column's right edge (same style as the comp GR meter, scale 0 … −40 dB), so he can *see* it working in pauses and staying shut during phrases. Knobs dim/disabled when the section is off.
4. **Section 3 — COMPRESSOR (middle):** section label + **Comp on/off** toggle; five small gold knobs in a row — Threshold, Ratio, Attack, Release, Makeup (smaller than the two main knobs; hierarchy reads at a glance). A slim **gain-reduction meter** at this section's right edge, as the mockup shows — display-only, reading the comp's current GR in dB (scale 0 … −18). Knobs dim/disabled when Comp is off. Under Makeup, the §6.3 warning line (10 px, muted gold), visible only when its condition holds, space reserved so the layout never jumps.
5. **Section 4 — EQ (right of compressor):** the **EQ response-curve display** on top (combined curve of all five bands, gold line on the dark grid, 20 Hz–20 kHz log axis, ±15 dB — as the mockup shows; display-only, no curve dragging in v1.1.0), **EQ on/off** toggle in the section header, and below the display the **five band gain knobs** — LOW, LOW MID, MID, HIGH MID, HIGH — each with its per-band on/off as a small toggle under the knob, and the band's **Freq and Q as mini-knobs** flanking/under the gain knob per §7.3 (shelves: Freq mini-knob only). The §7.4 hiss warning line sits under this section in the same style as the comp warning.
6. **Section 5 — OUTPUT (far right end, narrow column, ≈ 110 px):** added after the mockup was drawn, in the identical style: **Output Gain** gold knob (−24 … +24 dB, value box below, "dB"), and beside/under it the **stereo output meter** (§8.3) — two slim vertical bars, −60 … +3 dBFS, red above 0, peak-hold ticks and the latching clip light at the top. Section heading "OUTPUT." This column is last because the stage is last: the panel's left-to-right order *is* the chain order.
7. All new controls get APVTS attachments exactly as the existing ones do; all state must save/restore through the existing `getStateInformation` path (checked in §10).

---

## 10. (i) Verification criteria — Duke will test against these

**House rule, restated as a gate: a bench pass with a real-input fail is a FAIL.** Every criterion below is labelled **[bench]**, **[real]**, or **[both]**. Duke signs v1.1.0 only when *all* pass, and the verification report prints bench and real numbers side by side, in the style of Duke-Verification.md and the Dec 7 re-verification.

**Test material:**
- *Bench signals* (synthetic, 48 kHz, built by the test harness, same style as v1.0): (i) the original Duke bench — fan/AC noise + 120 Hz hum ≈ −30 dBFS RMS, voice-like harmonic signal f0 ≈ 120 Hz, syllabic bursts, noise-only passages before/after; (ii) **hiss bench** — white/pink hiss at −36 dBFS RMS flat to 16 kHz + the same voice-like signal, *plus sibilant bursts* (band-passed noise bursts 5–10 kHz, 80 ms, at voice level); (iii) **hum bench** — 60 Hz at −30 dBFS + harmonics to 960 Hz falling 6 dB/harmonic + voice-like signal, and a 50 Hz twin; (iv) **EQ bench** — swept sine / pink noise for band-response measurement plus a 1 kHz tone; (v) **gate bench** — voice-like phrases (f0 ≈ 120 Hz harmonic bursts with realistic 50–150 ms intra-phrase gaps and soft decaying tails) separated by ≥ 1 s pauses of steady noise at −40 dBFS, plus a held-level segment for expansion-law measurement; (vi) **comp bench** — clean voice-like bursts with a known 12 dB level step and known peaks for GR measurement.
- *Real input:* **Sonny's own vocal audio** — at minimum the Nov 29 recording used in every prior verification (untrimmed, silent head intact), plus, if Sonny supplies one before Phase 3, a raw vocal take with audible hiss/hum (a phone or untreated-room recording is ideal). If no new take is supplied, Duke verifies on the Nov 29 file and states that limitation in the report — and the hiss/hum **[real]** criteria below are then judged on whatever hiss/hum that file actually contains, with the measured input levels printed, never assumed.

**Working settings** unless a row says otherwise: Attenuation 70, Ambience 0, Noise mode, Hum Auto, Comp off.

| # | Criterion | Type | Pass bar |
|---|---|---|---|
| 0 | Unity passthrough, everything at zero/off (Att 0, Hum Off, Comp off) | bench | level diff ≤ 0.05 dB, ripple ≤ 0.2 dB |
| L | Latency honest — measured = reported | bench | 1024 samples, both |
| 1 | Broadband noise reduced in pauses (original criterion 1, must not regress) | bench | ≥ 10 dB at Att 70 |
| 2 | Noise reduced *under* the voice (not gate-only) | bench | ≥ 4 dB inter-harmonic |
| 3 | Voice harmonics preserved (original criterion 3) | bench | within ±2 dB at Att 70 |
| 4 | No over-gating / no dropouts in bursts | bench | as original criterion 4 |
| 5 | No pumping — pause RMS steady | bench | 50 ms RMS std < 1.5 dB |
| 6 | Ambience control still works | bench | ≥ 3 dB extra in 150–900 Hz band, Amb 0→85 |
| S1 | **Silent-start regression (v1.0.1)** — 0.5 s digital-silence head | bench | engages after silence: pause reduction ≥ 10 dB; output not bit-transparent (max abs diff > 0.001); voice harmonics within ±2 dB |
| H1 | **Hiss:** HF band (6–16 kHz) reduction in pauses, hiss bench | bench | ≥ 18 dB at Att 70; ≥ 24 dB at Att 100; and ≥ 4 dB better in-band than v1.0.1+fix code on the identical signal |
| H2 | **Hiss vs sibilance:** sibilant burst energy (5–10 kHz) preserved | bench | within ±2 dB at Att 70 |
| H3 | **Musical noise:** isolated tonal peaks in processed pauses | bench | none > 6 dB above surrounding residual floor in any 100 ms window, Att 70 and Att 100 |
| U1 | **Hum:** reduction at fundamental, hum bench (60 Hz set, Hum=60 and Hum=Auto) | bench | ≥ 30 dB at 60 Hz |
| U2 | **Hum:** reduction at harmonics 120–600 Hz / 660–960 Hz | bench | ≥ 25 dB / ≥ 20 dB |
| U3 | **Hum collateral:** voice harmonics at 100 Hz & 200 Hz preserved; hum-free signal broadband change with Hum on | bench | within ±1.5 dB; ≤ 0.5 dB |
| U4 | **Hum auto-detect:** correct fundamental on 60 Hz and 50 Hz benches | bench | correct choice ≤ 1 s after audible signal, both benches; no switching during voice-active passages |
| U5 | **Hum, 50 Hz set:** U1–U2 bars transposed to 50 Hz | bench | as U1/U2 |
| C1 | **Comp behaviour:** gain reduction on comp bench — steady burst 6 dB above threshold, Ratio 3:1 | bench | measured GR = 4.0 dB ± 0.5 dB (i.e. (6)×(1−1/3)); attack reaches 90% of target GR within 10 ms ± 30% at Attack 10 ms; release returns to within 1 dB of 0 GR in 100 ms ± 30% at Release 100 ms (voice-active conditions) |
| C2 | **Comp off = bypass** | bench | sample-exact (max abs diff = 0) with `compOn` off, all comp knobs at extremes |
| C3 | **Comp pause-freeze:** detector below Threshold−12 dB in a pause ≥ 300 ms | bench | GR holds (drift ≤ 0.5 dB across the pause); pause noise floor with Comp on + Makeup +6 dB rises ≤ 6.5 dB vs Comp off (i.e. makeup only — no extra release pumping) |
| C4 | **Comp zipper/artifacts:** sine sweep + voice bench through comp at fast settings (Attack 0.1, Release 10) | bench | no clicks: max sample-to-sample discontinuity attributable to gain change ≤ −40 dBFS; THD increase vs bypass ≤ 1 percentage point on a 1 kHz tone at 6 dB GR |
| G1 | **Gate closes in pauses (bench):** gate bench, Gate mode, Threshold −45, Range 30 dB, Hold 200, Release 150 | bench | pause noise in the second half of each ≥ 1 s pause reduced by **≥ 25 dB** vs gate off; gate reaches within 1 dB of full Range no earlier than Hold + Release after phrase end — no premature shut |
| G2 | **Expander is gentler than Gate (bench):** gate bench held-level segments 10 dB and 20 dB below Threshold (held at −55 / −65 dBFS with Threshold −45) | bench | Expander 2:1: measured GR = **10 ± 1.5 dB** at −55 and **20 ± 2 dB** at −65 (the proportional law, measured). Gate at the same levels: GR = full Range, **30 ± 1 dB** at both. **Expander GR at −55 must be ≥ 10 dB less than Gate GR** — the gentleness difference, measured, not asserted |
| G3 | **Gate/Expander off = transparent** | bench | sample-exact (max abs diff = 0) with `gateOn` off, all gate knobs at extremes, both modes |
| G4 | **No chatter / no zipper:** gate bench pause with noise wobbling ±2 dB around the close-threshold | bench | ≤ 1 open/close cycle per pause; no gain step attributable to the gate > −40 dBFS sample discontinuity |
| E1 | **EQ boost measures as set (bench):** Band 4 peaking, +6 dB at 4 kHz, Q 1.0, all else flat — response at 4 kHz on EQ bench | bench | **+6.0 dB ± 0.5 dB** vs EQ off; response at 500 Hz and 12 kHz within ±1.0 dB of flat |
| E2 | **EQ cut measures as set (bench):** Band 2 peaking, −8 dB at 300 Hz, Q 1.0 | bench | **−8.0 dB ± 0.5 dB** at 300 Hz; response at 60 Hz and 3 kHz within ±1.0 dB of flat |
| E3 | **EQ shelves (bench):** Band 1 low shelf +6 dB @ 100 Hz; Band 5 high shelf −6 dB @ 10 kHz (separate runs) | bench | +6.0 ± 0.5 dB at 50 Hz, within ±1 dB of flat at 1 kHz / −6.0 ± 0.5 dB at 16 kHz, within ±1 dB of flat at 1 kHz |
| E4 | **EQ bypass transparency:** `eqOn` off with all bands at extremes; and separately all gains 0 dB with `eqOn` on | bench | sample-exact (max abs diff = 0) for EQ-off; ≤ 0.1 dB level diff, ripple ≤ 0.2 dB for all-gains-zero |
| E5 | **EQ no zipper/clicks:** automate each band's gain −15 → +15 dB over 100 ms on the voice bench | bench | no clicks: gain-change-attributable sample discontinuity ≤ −40 dBFS |
| E6 | **EQ ↔ noise interaction (end-to-end):** original bench, Att 70, Band 5 +6 dB vs Band 5 flat | bench | pause HF-band level rises by **≤ 6.5 dB** (the boost and no more — no extra hiss regeneration), and pause HF level remains ≥ 10 dB below the unprocessed input |
| O1 | **Output stage transparent at 0 dB:** full chain, `outputGain` = 0 | bench | sample-exact vs the same chain with the output stage removed/bypassed in the harness (max abs diff = 0) |
| O2 | **Meter accuracy (bench):** steady tones at −20, −6, −1 dBFS through the full chain at Output 0 | bench | meter bar and peak-hold read within **±0.5 dB** of the rendered output's measured peak at each level; clip light latches on a 0 dBFS tone and does not latch at −1 dBFS |
| O3 | **Output gain no clicks:** automate Output −24 → +24 dB over 100 ms on the voice bench | bench | no clicks (same bar as E5) |
| C5 | **End-to-end:** NR + Comp on (preset §6.2, Makeup +3 dB) on original bench | bench | pause noise still ≥ 8 dB below input; voice harmonics within ±2 dB *after* accounting for the measured GR/makeup (report the arithmetic) |
| R1 | **Real input — knobs audibly work:** Nov 29 file, untrimmed, processor path (not just raw DSP) | real | Att 0 = unity (≤ 0.05 dB); Att 100 changes pause level by ≥ 4 dB vs Att 0 *or* Duke prints the band analysis showing why this clip's pause (known music-tail hard case) caps lower — with the hiss/hum band numbers (R2/R3) still required to move |
| R2 | **Real input — hiss:** HF band (6–16 kHz) in the file's quietest pause, Att 70 vs bypass | real | ≥ 6 dB reduction, **or** measured input HF pause level printed and shown to already be ≤ −55 dBFS (nothing to take) — one of the two, with numbers |
| R3 | **Real input — hum:** if a 50/60 Hz component ≥ −50 dBFS exists in the file, its level at Att 70 / Hum Auto vs bypass | real | ≥ 15 dB reduction at the fundamental (real-world bar is lower than bench — the file's hum, if any, arrives mixed with music energy at the same frequencies) |
| R4 | **Real input — voice preserved end-to-end:** loud vocal section level + harmonic profile, full v1.1.0 chain at working settings (Comp on, preset, Makeup +3) vs bypass | real | section RMS within ±1 dB after makeup arithmetic; no section of the vocal drops > 3 dB vs bypass at any 100 ms window (no eaten phrases) |
| G5 | **REAL input — word starts survive:** Nov 29 file (and any new raw take), two runs — Expander defaults and Gate defaults (§5.2) — vs gate off; phrase onsets located on the unprocessed file | real | for every detected phrase: onset timing shift **≤ 5 ms**, and energy of the first 50 ms of the phrase within **±1.5 dB** of gate-off. One clipped onset = FAIL |
| G6 | **REAL input — word endings survive:** same runs; phrase offsets (last 150 ms of each phrase, incl. decaying tails) | real | offset energy within **±2 dB** of gate-off for phrases whose tail stays above Threshold, and detected phrase duration shortens by **≤ 30 ms** vs gate-off. Tails that fall *below* Threshold are expected to fade faster — those are reported with numbers, not counted as failures, and Sonny hears them in the R5 renders |
| G7 | **REAL input — pauses actually get quieter:** same runs, inter-phrase pauses ≥ 500 ms | real | pause RMS in the last 300 ms of each pause reduced by **≥ 10 dB** (Expander defaults) / **≥ 20 dB** (Gate defaults) vs gate-off — the section earns its place on real material, per the house rule |
| E7 | **EQ on REAL input:** Nov 29 file (and any new raw take), full chain at working settings. Two moves, measured on the vocal sections by band analysis vs the identical chain with EQ off: (a) Band 4 **+6 dB @ 4 kHz**; (b) Band 2 **−6 dB @ 300 Hz** | real | (a) 4 kHz band energy rises **+6.0 ± 1.0 dB**; (b) 300 Hz band energy falls **−6.0 ± 1.0 dB**; in both runs, bands a full two octaves away move ≤ 1.0 dB. Wider tolerance than bench (±1.0 vs ±0.5) because real vocal energy is not a test tone — stated, not hidden |
| E8 | **EQ bypass on REAL input:** same file, `eqOn` off, all EQ knobs at extremes | real | output identical to the same chain with EQ section removed (≤ 0.05 dB level diff on every 100 ms window) |
| O4 | **Output gain on REAL input:** same file, Output set to **+6 dB**, then **−6 dB** (separate renders), rest of chain fixed | real | whole-file RMS and the loud vocal section RMS each move **+6.0 ± 0.25 dB** / **−6.0 ± 0.25 dB** vs the Output-0 render |
| O5 | **Meter on REAL input:** the O4 +6 dB render | real | meter peak-hold value recorded during playback/render matches the rendered file's measured true peak within **±0.5 dB**; if the +6 dB render clips, the clip light must have latched — a clipped render with an unlit clip light is a FAIL |
| R5 | **Real input — Sonny's ear** | real | Duke delivers before/after renders (same format as the v1.0.1 A/B files) at Att 50 and Att 70, with and without Comp, plus one render with Sonny's first EQ/output settings once he dials them in. **Sonny's verdict is the final criterion.** A measured pass that Sonny hears as eating his voice is a FAIL, and Duke's report must say which settings he rejected. |

**Regression rule:** criteria 0–6 and S1 are the *existing* v1.0.1 + Dec 7 fix bars, unchanged. v1.1.0 does not get to trade old passes for new features. If any new mechanism (path H, hum comb, comp, EQ, output stage) breaks an old bar, the mechanism gets fixed or scoped down — the bar does not move.

**State/UI checks (bench, quick):** all new parameters (`humMode`, `compOn`, `compThreshold`, `compRatio`, `compAttack`, `compRelease`, `compMakeup`, all `eqBand*` + `eqOn`, `outputGain`, `gateOn`, `gateMode`, `gateThreshold`, `gateDepthGate`, `gateDepthExp`, `gateAttack`, `gateHold`, `gateRelease`) save and restore exactly through host state; Hum selector and Comp toggle respond through the APVTS/host path (the Dec 7 lesson: test through the real processor and the compiled VST3 in a host harness, not only the raw DSP class).

---

## 11. What v1.1.0 deliberately does NOT do

- No drag-the-curve EQ editing and no graphic EQ — the 5-band parametric design in §7 is the whole EQ. No extra EQ bands beyond the five.
- No limiter or clipper after the output gain — the meter + clip light (§8.3) inform Sonny; nothing silently processes the final level.
- No auto-makeup, no stereo-linked compression, no lookahead limiting, no de-esser (the sibilance guard protects "s" sounds; it does not process them).
- No change to FFT size, hop, or latency; no change to the Noise/Room mode behaviour; no new noise-reduction knob.
- No AAX change: still VST3 + standalone via PatchWork in Pro Tools 12, exactly as v1.0.1. This spec does not alter the format situation and the README must keep saying so plainly.

## 12. Build order for Victor (suggested, Duke's call on sequence)

1. Hum comb (§3) — self-contained, testable alone against U1–U5.
2. Hiss path H + HF tracker (§2) with the §4 fences (floor gating + oversubtraction caps) — build the fences *with* the path, not after.
3. Harmonic-preservation widening (§4.4) + smoothing changes (§4.5).
4. Gate / Expander (§5) — independent module, testable against G1–G4 with NR bypassed (feed it the gate bench directly).
5. Compressor (§6) — independent module, testable against C1–C4 with NR bypassed.
6. EQ (§7) — biquad cascade, testable alone against E1–E5 with NR/comp bypassed.
7. Output gain + meter (§8) — testable against O1–O3.
8. UI (§9, mockup-matched) + state, then full §10 run: bench first, real input second, A/B renders for Sonny last.

— Duke (Sound), Dec 7, 2026. *Spec only — no plugin code written. Victor builds; Duke verifies; Sonny's ear decides.*
