# Addendum to Duke's Upgrade Spec — NuVox v1.1.0
## Compressor Activity Meter — thin, opposite-direction (CORRECTED)
### By Duke (Sound), NuWorld Inc. AI Team — Dec 7, 2026
### Adds to: Duke-Upgrade-Spec.md §6 (Compressor), §9 (UI) and §10 (Verification). Spec only — no code.
### Requested by Sonny Boii Jr, Dec 7, 2026 (fifth addition to v1.1.0) — design corrected by Sonny the same day; this version supersedes the earlier warning-meter framing in full.

---

## ⚠ TOP LINE FOR VICTOR — CORRECTED DESIGN, READ THIS FIRST

**There is NO engage point and NO threshold constant.** (An earlier draft of this addendum gated the meter at −10 dB GR; Sonny corrected that, and the gated design is withdrawn — do not build it, and delete any engage-point constant if one was started.)

The corrected design, in one paragraph: **the compressor's original gain-reduction meter stays exactly as it is — unchanged in scale, direction and behaviour. Beside it sits a new THIN meter that fills in the OPPOSITE direction and shows the compression ACTIVITY itself — the current gain reduction, in real time, from the first dB.** As the compressor works harder, the thin meter moves further, in step with the GR, so Sonny can watch it working. The only place a "too much" idea survives is **colour**: the deep-reduction part of the thin meter's travel is coloured red (red zone starts at 10 dB GR, §A2) — colouring only, never a gate. Below that, the meter still moves and shows everything.

---

## A1. What Sonny asked for, in plain language

Sonny wants to **see the compressor working**. The main GR meter already shows gain reduction the normal way. The new thin meter sits right beside it, runs the other way, and mirrors the same gain reduction live — small GR, small movement; big GR, big movement — so the two meters together make the compression's activity easy to watch at a glance, the way you'd watch two needles dancing against each other. If the needle climbs up into the red stretch at the top, that's the visual cue that the reduction is getting deep — but the meter's job is showing **all** of the compression as it happens, not waiting for trouble before it moves.

## A2. Scale, source and the red zone

**Signal source:** the exact same gain-reduction value (dB, magnitude) that drives the main GR meter — the GR actually being applied to the audio, post-detector, **before** makeup gain (makeup is static gain, not compression; it must never move this meter). Display-only, like every meter in this spec: it must not affect the audio path in any way (verified by W5).

**Scale — full travel = 0 to 18 dB of GR, linear in dB:**
- **Fill fraction = GR magnitude / 18, clamped to 0 … 1.** GR 0 → empty · GR 4.5 dB → ¼ full · GR 9 dB → ½ full · GR 13.5 dB → ¾ full · GR 18 dB and beyond → full.
- This deliberately uses the **same 0 … −18 dB scale as the main GR meter** (§9, item 4 of the main spec), so the two meters' tick marks line up side by side and their fills can be compared directly, dB for dB — they are two views of one number. (If GR ever exceeds 18 dB the thin meter simply sits at full; the main meter behaves exactly as it already does — unchanged.)
- The meter shows GR **from the first fraction of a dB** — there is no dead band, no minimum, no hysteresis, no hold. GR = 0 ⇒ meter at zero; GR moving ⇒ meter moving.

**Red zone — colouring only, starts at 10 dB GR:**
- The portion of the thin meter's travel corresponding to **GR above 10 dB** is the red zone: mark it on the track (a red-tinted stretch of the track background and/or a red "−10" tick line at that height, in the same small muted style as the main meter's scale).
- **Fill colour:** fill up to the 10 dB line renders in the section's normal **gold**; any fill **above** the 10 dB line renders **red** (the same red family as the §8.3 clip indicator — Victor may reuse that exact colour). So a hard-working moment shows gold climbing into a red tip — the deeper past 10, the more red shows. Nothing about the meter's movement, scale or timing changes at the line; only the colour does.
- **Why 10 dB, briefly:** with the §6.2 defaults (Threshold −18 dB, Ratio 3:1), healthy vocal levelling runs about **3–6 dB** of GR and strong peaks legitimately touch **7–8 dB**; sustained reduction **past ~10 dB** is where a vocal starts sounding squashed — flattened dynamics and likely pumping (§6.3). So gold covers the healthy working range, and red marks the deep end. It is a colour cue, not a verdict and not a gate.

## A3. Ballistics — it must TRACK, not interpret

This meter is a mirror, so its ballistics rule is simple: **add nothing.**

- **No extra smoothing, lag, attack or release of its own.** The thin meter displays the same GR value the main meter displays, with the same smoothing that value already has (the comp's detector ballistics, §6.1). Whatever the main meter shows at a given moment, the thin meter shows the same dB at the same moment, in the opposite direction.
- **No peak-hold, no hysteresis, no freeze of its own.** (The §6.3 pause-gain freeze acts on the compressor's GR itself, so if GR holds in a pause, both meters hold together — that is correct tracking, not a meter feature.) If GR falls, the thin meter falls with it, immediately.
- Updates at the editor's normal meter refresh rate, smooth per-frame, no steps — the §10 no-zipper spirit applies to the display too.

## A4. Layout — what "opposite direction" means, concretely

Per §9, item 4 of the main spec, the main GR meter is a slim vertical bar at the Compressor section's right edge, scale 0 … −18 dB: **0 at the top, and it fills DOWNWARD** as gain reduction increases (the standard GR-meter convention — the bar drops as the level is pushed down). **That meter does not change in any way.**

The thin activity meter is its mirror image:

1. **Placement:** immediately beside the main GR meter (to its right, inside the same Compressor column), **same height, same top and bottom edges**, separated by a small gap (≈ 2–3 px). **Width ≈ ⅓ of the main meter's width** — visibly the junior meter.
2. **Zero at the BOTTOM, fills UPWARD.** The thin meter's empty point is its bottom edge. Fill grows **up** from the bottom as GR increases, reaching the top (full) at 18 dB GR. Because both meters share the same 0–18 dB scale and the same physical height, **at every moment the two fills have the same length in dB terms and move in opposite directions** — the main bar descends from the top, the thin bar climbs from the bottom, by the same amount, at the same time. That mirror movement is the whole point: the activity reads at a glance.
3. **Red zone position:** with zero at the bottom and 18 dB at the top, the red zone is the **top stretch of the track, above the −10 dB line** (which sits 10/18 of the height up from the bottom). One scale mark only: the **"−10"** tick at the red-zone boundary. No other numbers on the thin meter.
4. **Label:** "ACTIVITY" — small, muted, above the thin meter (rotated vertical text is acceptable if the column width forces it). Not "warning," not "too much" — the label matches the corrected job: showing the compression working.

## A5. Verification criteria (added to §10 — Duke will test against these)

Same house rule as §10: **[bench]** and **[real]** both required; a bench pass with a real-input fail is a FAIL. "Measured GR" below means the gain reduction measured from the audio / harness reference (the C1 method), not merely what either UI meter claims. "Thin-meter reading" means the dB value recovered from the thin meter's fill fraction × 18.

| # | Criterion | Type | Pass bar |
|---|---|---|---|
| W1 | **Tracks GR at several depths (bench):** comp bench driven to steady measured GR of **3 dB, 6 dB, 10 dB and 14 dB** (± 0.5 dB each, settings printed) | bench | at each depth, thin-meter reading = measured GR **± 0.5 dB**, sustained for the full steady passage — including the small depths (3 dB must show clearly above zero; this criterion is what kills any leftover engage-point gating) |
| W2 | **Zero when GR is zero (bench):** (a) signal held entirely below threshold (no compression); (b) `compOn` off at high input level | bench | thin meter reads **exactly zero** (no fill, no creep) in both runs, for the full duration |
| W3 | **Real-time tracking, no added lag (bench):** comp bench with a step change producing GR 0 → ≈ 12 dB and back, plus a release ramp at Release 100 ms | bench | at every sampled meter frame, thin-meter reading and main-meter reading agree within **± 0.5 dB**; the thin meter reaches within 1 dB of the new GR no later than the main meter does — any extra smoothing, hold or delay in the thin meter is a FAIL |
| W4 | **Real input — tracks the vocal (real):** Nov 29 file (and any new raw take), two runs: (a) §6.2 preset at normal working settings; (b) comp deliberately driven hard (threshold lowered and/or ratio raised — settings printed) so measured peak GR exceeds 12 dB | real | in both runs, thin-meter reading sampled across loud, medium and quiet passages = measured GR **± 1.0 dB** (wider tolerance than bench, real-material rule as in E7); meter at zero in every passage where measured GR is 0; in run (b), fill visibly enters the red zone exactly when measured GR passes 10 dB and shows gold-only below it |
| W5 | **Original GR meter unchanged + display-only (bench):** the W1/W3 runs repeated comparing the main GR meter against the pre-addendum build's main-meter behaviour on identical input; plus full-chain renders with the activity meter present vs removed | bench | main meter scale, direction and readings **unchanged within ± 0.5 dB** at every depth and step; renders with/without the thin meter **sample-exact** (max abs diff = 0) — the new meter changes no audio and no existing meter behaviour, ever |

## A6. The honest line

**What this meter can and cannot tell you:** it shows you exactly how hard the compressor is working, moment by moment — it **cannot** tell you whether that amount of squeeze sounds right on *this* song, because a brief climb into the red on a belted chorus note can be exactly right while a steady reading below it can already sound lifeless; **the meter is the guide, your ears are still the judge.**

---

— Duke (Sound), Dec 7, 2026. *Addendum to the v1.1.0 upgrade spec (corrected version) — spec only, no plugin code written. Victor builds; Duke verifies (W1–W5 join §10); Sonny's ear decides.*


---

# PART 2 — SIXTH ADDITION: TUBE / VARI-MU COMPRESSOR CHARACTER
### Added Dec 7, 2026 (Sonny's sixth addition to v1.1.0). Applies to Duke-Upgrade-Spec.md §6.
### This part supersedes §6.1/§6.2 and §10 criterion C1 **only where they conflict** (static ratio, 6 dB knee, fixed release timing) — everything else in §6 stands, including the §6.3 pause-gain freeze and the manual-makeup rule.

## B1. What "tube / vari-mu" means here, in plain language

A tube (vari-mu) compressor doesn't grab the vocal at a fixed ratio the instant it crosses a line. It **leans in gradually**: the harder the signal pushes, the higher the effective ratio gets, and its timing **breathes with the music** — recovering quickly from a single loud word, but settling slower when the singer has been loud for a while, so it never pumps or snatches. And the tube stage itself adds a touch of **warmth** — gentle harmonic richness that grows as the compressor works harder. That's the sound Sonny asked for: smooth, warm, never harsh. The specs below make that behaviour concrete and testable, not just a vibe.

## B2. Vari-mu gain law — progressive ratio, wide soft knee (Victor)

Replace the §6.1 static gain computer (`GR = (threshold − level) × (1 − 1/ratio)`, 6 dB knee) with a **progressive curve**:

- **Knee: effectively ≈ 18 dB wide.** Gain reduction begins gradually about **9 dB below** the Threshold knob's value and reaches full behaviour about **9 dB above** it. There is no corner anywhere: the GR curve must be continuous in value **and** slope at every point (a smooth shaping function — e.g. polynomial / tanh-style soft transition — is Victor's implementation choice; the table below is the contract).
- **Ratio rises with level (the vari-mu signature).** The Ratio knob sets the **nominal** ratio, reached around +10 dB above threshold. Below that, the effective ratio ramps up from ≈ 1:1 at the knee's foot; above +10 dB it keeps rising gently, capped at **2× the nominal ratio** at extreme levels (deep passages lean toward limiting, never reach a hard wall).
- **Target GR curve** — steady signal, Ratio knob 3:1, ballistics settled (tolerance ± 0.7 dB, verified by T1):

| Signal level vs Threshold | −10 dB | −5 dB | 0 dB | +5 dB | +10 dB | +15 dB | +20 dB |
|---|---|---|---|---|---|---|---|
| **Gain reduction** | 0 dB | ≈ 0.5 dB | ≈ 2 dB | ≈ 4.5 dB | ≈ 7.5 dB | ≈ 11 dB | ≈ 15 dB |

  Read it as: gentle at first touch (slope near 0), nominal 3:1 behaviour through the working range (slope ≈ 0.67), firming up deep (slope ≈ 0.75–0.8, effective ratio ≈ 4–5:1). For other Ratio knob settings, scale the curve's slopes by the same law — nominal slope (1 − 1/R) at +10 dB, foot at −9 dB, cap at 2× nominal.
- Threshold, Ratio, Attack, Release and Makeup knobs keep their §6.2 ranges and defaults. What changes is what the numbers *mean*: Threshold is now the **centre of the knee**, not a hard line, and Attack/Release are **centres of a program-dependent range** (§B3). The README wording must say this in plain language ("the comp leans in gradually around the threshold — that's the tube way").

## B3. Program-dependent ballistics — timing that breathes with the take

Attack and Release are no longer fixed time constants. Each is modulated by what the signal has been doing, within these bounds (values at the §6.2 defaults, Attack 10 ms / Release 100 ms; the knobs scale the whole window proportionally):

- **Attack — never grabs a transient.** Two detector branches (fast ≈ 1 ms, slow ≈ 30 ms) watch the input. When a level jump is an **isolated spike** (fast branch exceeds slow branch by > 6 dB, duration < ≈ 30 ms — a consonant snap, a pick/pluck edge), the effective attack **slows to ≈ 2.5× the knob value (≈ 25 ms at default)**, letting the transient's edge through instead of snatching it. Under **sustained** loud signal the effective attack settles to the **knob value (≈ 10 ms)**. Effective attack therefore lives in the range **knob × 1.0 … knob × 2.5**, moving smoothly — no switching steps.
- **Release — fast after a word, slow after a passage.** A **compression-history integrator** tracks how long the comp has been working (builds over ≈ 1.5 s of sustained GR > 2 dB; forgets over ≈ 3 s of quiet). Effective release time constant = **knob × (0.8 + 3.2 × history)**, hard-capped at **1200 ms**: at the 100 ms default that's **≈ 80–150 ms recovery after brief peaks** (a single loud word lets go quickly, ready for the next phrase) rising to **≈ 400 ms under sustained compression** (a loud chorus releases slowly and evenly instead of breathing between every word). This is the classic vari-mu release behaviour and the main anti-pumping mechanism; it works **with** the §6.3 pause-gain freeze, which still applies unchanged on top.
- **Smoothness law (both directions):** the GR value may never jump. Beyond the ballistics above, apply a final GR slew limit on **release** of **≤ 30 dB per second** measured over any 50 ms window — recovery is always a glide, never a step or a bounce (measured by T3/T5).

## B4. Tube warmth — saturation that grows with the compression

- **Where and how:** a gentle soft-saturation stage **inside the compressor section**, after the gain reduction is applied, before Makeup. Implementation is Victor's choice (an asymmetric soft-clip / tanh-family shaper is the natural fit), with **one requirement: the asymmetry is what produces the even-order character, and the stage must be clean when it isn't being driven** (see the drive law below). Light oversampling (2×) of the shaper is recommended to keep its harmonics from turning harsh up top.
- **Character: even-order first.** The **2nd harmonic dominates**; the 3rd is present but sits **≥ 6 dB below the 2nd**; 4th is lower still; **harmonics 5th and above stay ≤ −55 dB relative to the fundamental** at any setting. Warm and round, never fizzy or edgy.
- **Drive law — tied to gain reduction, exactly:** the saturation drive is a function of the **smoothed GR magnitude** (the same GR value that feeds both meters, §B6), and nothing else:
  - **GR = 0 → saturation fully out.** No GR, no colour, bit-clean contribution (the stage contributes nothing measurable — T4 measures this).
  - **GR ≈ 3 dB (light working compression) → added THD ≈ 0.2–1.0%**, 2nd-harmonic-led. A hint of warmth.
  - **GR ≈ 6 dB → added THD ≈ 0.8–2.5%.** Clearly warmer, still clean.
  - **GR ≈ 10–12 dB → added THD ≈ 2–4%, and that is the CEILING.** The drive law **saturates at 12 dB GR**: beyond that, more compression adds **no more distortion** — the warmth tops out, it never keeps growing into audible grit. **Added THD must never exceed 4% at any GR, any settings.**
- **Level honesty:** the saturation stage is loudness-compensated — at equal GR, output RMS with the warmth active vs inactive (internal test toggle only, not a user control) stays within **± 0.5 dB**. Warmth must be heard as *tone*, not as "louder."

## B5. THE DECISION — no Warmth knob. The colour is built in, tied to GR.

**Decision: NO "Warmth/Drive" knob in v1.1.0.** The saturation is built into the compressor exactly as §B4 specifies — driven solely by the smoothed gain-reduction amount, starting at zero, ceilinged at 12 dB GR / 4% added THD.

Justification, in plain sentences: **Sonny sets this compressor by ear with Threshold and Ratio; the warmth following the compression automatically means the harder he leans on the vocal, the warmer it gets — one decision, one sound, nothing extra to learn or to set wrong.** A separate knob would invite the two failure modes this box exists to avoid — warmth with no compression (grit on a clean take) and heavy compression with the warmth forgotten — and §B4's ceiling already guarantees the built-in colour can never reach obvious distortion. (Victor: build it as you were told — saturation tied to GR as the structure; if Sonny ever asks for a knob in a later version, §B4's drive law becomes the knob's default path and nothing else changes.)

## B6. The meters — UNCHANGED by the tube behaviour

Both meters from Part 1 of this addendum (the corrected fifth addition) keep working **exactly as specified there — no adjustment needed**:

- The **original GR meter** is unchanged in scale, direction and behaviour; it simply displays the vari-mu GR now, which is still one GR value in dB.
- The **thin opposite-direction activity meter** still mirrors that same GR value in real time, 0–18 dB full travel, gold below the 10 dB line and red above it, with **no ballistics of its own**. Because the tube ballistics (§B3) make the GR itself move more smoothly, both meters will *move* more smoothly — that is the compressor behaving better, not a meter change, and Part 1's W1–W5 criteria apply to the tube build exactly as written (W3's "no later than the main meter" test is unaffected: both meters still read the same value at the same moment).

## B7. Verification criteria — T-series (added to §10; Duke will test against these)

Same house rule: **[bench]** and **[real]** both required. Note for the report: §10 criterion **C1 is superseded by T1/T2** (it tested the old static-ratio curve and fixed release); C2–C5 stand, with C3/C5 read against the tube ballistics.

| # | Criterion | Type | Pass bar |
|---|---|---|---|
| T1 | **Vari-mu curve:** comp bench, steady bursts at −5, 0, +5, +10, +15, +20 dB vs Threshold, Ratio 3:1, ballistics settled | bench | measured GR within **± 0.7 dB** of the §B2 table at every point, and GR monotonically increasing across the sweep — no flat spots, no corners (successive 1 dB input steps change GR by ≤ 1 dB, smoothly) |
| T2 | **Program-dependent release:** (a) isolated 50 ms burst producing ≈ 8 dB GR; (b) 2 s sustained passage at ≈ 8 dB GR, then silence; Release knob 100 ms in both | bench | (a) GR returns to within 1 dB of 0 in **80–250 ms**; (b) the same return takes **≥ 1.8× longer than (a)** and lands in **300–900 ms** — the adaptation, measured both ways, not asserted |
| T3 | **No harsh grabbing (bench):** comp bench level steps (up and down) at fast knob settings; GR trace recorded | bench | GR rise is monotonic with **overshoot ≤ 0.5 dB** and no oscillation > 0.3 dB after settling; release slew ≤ **30 dB/s** over any 50 ms window; no gain step attributable to the comp > −40 dBFS sample discontinuity (the C4 bar, restated for the tube build) |
| T4 | **Warmth grows with depth — and stops (bench):** 1 kHz tone + voice-like harmonic signal driven to GR ≈ 0, 3, 6, 10 and 16 dB (settings printed) | bench | added THD: **≤ 0.1%** at GR 0 · **0.2–1.0%** at GR 3 · **0.8–2.5%** at GR 6 · **2–4%** at GR 10 · **≤ 4%** at GR 16 (the ceiling holds past the 12 dB drive cap); at every depth, **2nd harmonic ≥ 6 dB above 3rd**, harmonics ≥ 5th ≤ **−55 dB** vs fundamental; RMS vs warmth-inactive within **± 0.5 dB** at equal GR |
| T5 | **No pumping on a REAL vocal phrase:** Nov 29 file (and any new raw take), tube comp at working settings reaching 4–7 dB GR on phrases; inter-phrase pauses ≥ 500 ms analysed | real | pause RMS (50 ms windows, excluding the first 100 ms of each pause) **std < 1.5 dB** — the criterion-5 bar, now on the tube build; GR trace in pauses shows **no periodic swing > 1 dB peak-to-peak** (no breathing cycle locked to the release); no phrase onset loses > 1.5 dB of its first 50 ms vs comp-off (the G5 onset bar, applied to the comp) |
| T6 | **Warmth on REAL input, in the healthy band:** same file, sustained vocal sections measured in two runs — light (GR ≈ 3 dB) and driven (GR ≈ 9–11 dB), levels matched within ± 0.5 dB after makeup arithmetic | real | 2nd-harmonic level relative to fundamental **rises ≥ 4 dB** from the light run to the driven run; total THD **≤ 1.5%** in the light run and **≤ 4%** in the driven run; no section shows harmonics ≥ 5th above **−50 dB** vs fundamental (real-material tolerance, stated) — warmer when worked harder, never distorted |

---

— Duke (Sound), Dec 7, 2026. *Part 2 addendum to the v1.1.0 upgrade spec — spec only, no plugin code written. Victor builds; Duke verifies (T1–T6 join §10, C1 superseded as noted); Sonny's ear decides.*
