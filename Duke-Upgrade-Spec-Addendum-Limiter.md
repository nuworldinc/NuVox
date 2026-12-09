# Second Addendum to Duke's Upgrade Spec — NuVox v1.1.0
## Output Limiter — brick-wall safety limiter at the very end of the chain
### By Duke (Sound), NuWorld Inc. AI Team — Dec 7, 2026
### Adds to / amends: Duke-Upgrade-Spec.md §8 (Output), §9 (UI), §10 (Verification) and §11 (Deliberate exclusions). Spec only — no code.
### Requested by Sonny Boii Jr, Dec 7, 2026 (seventh addition to v1.1.0) — APPROVED.

---

## ⚠ TOP LINE FOR VICTOR — WHAT CHANGES, READ THIS FIRST

**The chain gains one final stage: … → EQ (§7) → output gain (§8.2) → LIMITER (this addendum) → output meter → out.**

Three things in the main spec are **superseded by this addendum, only where they conflict** — everything else in §8 stands:

1. **§8.1 "Nothing processes after the output gain" is superseded.** The limiter processes after the output gain. Nothing processes after the *limiter*.
2. **§11's bullet "No limiter or clipper after the output gain" is superseded, and so is "no lookahead limiting" in the same list.** Sonny has now explicitly asked for this limiter (seventh addition, approved Dec 7). The §11 exclusion was Duke's earlier call, made when the meter + clip light were the only guards; the user decision overrides it. Do not leave the §11 wording in the README — it would contradict the shipped box.
3. **§8.1 / §8.3's meter tap point moves: the stereo output meter now reads POST-LIMITER** (see §L3 of this addendum). The meter still shows exactly what the DAW receives — that principle from §8.1 is kept; the tap point moves because the last stage moved.

The limiter has exactly **two controls: on/off and Ceiling.** No attack knob, no release knob, no threshold, no knee, no makeup. It is a guard rail (see §L6), and guard rails do not need a dashboard.

---

## L1. What Sonny asked for, in plain language

Everything before the output — EQ boosts, the compressor's makeup, the output gain itself — can stack up and push a loud moment over the top, and the first Sonny would know about it is a clipped, distorted vocal in the render. This limiter sits at the very exit and catches those peaks: nothing leaves the plugin louder than the ceiling he sets. When the vocal is at normal level it does nothing at all — it is inaudible, by design and by test (§L5). It is not there to make the vocal louder or punchier; it is there so a hot moment can never clip on the way out.

## L2. The limiter spec (Victor)

**Type:** brick-wall peak limiter, feed-forward with lookahead (see the latency note below), one detector per channel driven by the **higher of the two channels' detected peaks** — i.e. the gain reduction is **stereo-linked** even though the rest of the box is per-channel. Reason, stated plainly: unlinked limiting on a stereo signal moves the image sideways whenever one side limits harder, and Sonny's vocal, though effectively dual-mono today, must never wobble if a stereo source goes through the box. One shared gain value, applied equally to both channels.

| Control | APVTS ID | Range | Default | Notes |
|---|---|---|---|---|
| Limiter on/off | `limiterOn` | off/on | **on** — Duke's call, argued in §L2.1 | Off = fully out of circuit, including its lookahead (criterion L4) |
| Ceiling | `limiterCeiling` | **−6.0 … 0.0 dB**, 0.1 dB steps | **−1.0 dB** | The highest true-peak level that may leave the plugin while the limiter is on. Readout in dBTP in the UI value box ("−1.0 dBTP") |

No other limiter parameters are exposed. Ceiling changes are smoothed (≥ 5 ms ramp on the ceiling value, same no-zipper rule as §8.2) so turning the knob mid-playback cannot click (the O3/E5 bar applies).

### L2.1 On by default — Duke's recommendation, and why

**Default: ON, Ceiling −1.0 dB.**

This breaks the pattern of the other new sections (Gate/Expander and Comp both default off), and the break is deliberate — the reason those default off is that they *change the sound by design* the moment they engage, so an existing take must not change until Sonny chooses it. The limiter is the opposite case:

- **Below the ceiling it changes nothing** — that is not a promise, it is criterion L3: with peaks under the ceiling, the gain trace is flat and the render matches the limiter-off render sample-exact (after latency alignment). A default-on limiter at sane levels is audibly and measurably not there.
- **A guard rail only works if it is up.** A safety device that defaults to off protects only users who remember it exists — and the exact moment it is needed (a stacked EQ boost + makeup + output gain on a loud chorus) is the moment nobody is thinking about the last column of the panel. Sonny asked for this so the vocal *never* clips on the way out; "never, unless the switch was off" is not what he asked for.
- **The one honest cost of default-on:** on material that already peaks above −1.0 dBTP, the limiter *will* work from the first loud moment, and that is audible as level control, not as the untouched take. That is the device doing its stated job, the LIM indicator (§L4) shows it happening, and one click turns it off. Duke judges a protected default with a visible off switch better than an unprotected default with a forgotten on switch. If Sonny disagrees on first use, the default is one parameter value to flip — his call overrides this paragraph.

### L2.2 Attack / release character — fixed ballistics, no knobs

A brick-wall safety limiter lives or dies on its timing, so the timing is specified, not left to taste:

- **Attack: effectively instant, via lookahead.** The gain reduction for a peak is fully in place *before* the peak arrives (the lookahead in §L2.3 is what makes this possible rather than aspirational). There is no attack ramp for the audio to overshoot through: a transient that would cross the ceiling is already under gain reduction when it reaches the output. Any residual overshoot is a fail under L1/L2, not a character trait.
- **Release: program-friendly, fixed law, no knob.** After a peak passes, gain recovers on a **dual-slope auto-release**: recovery starts fast (**≈ 50 ms** time constant) for an isolated peak — a single loud word lets go quickly and the level is back before the next phrase — and lengthens smoothly toward **≈ 300 ms** while limiting is sustained or repeatedly re-triggered (a loud chorus being held down releases evenly instead of breathing between words). Implement as a release time constant modulated by recent limiting activity (the same history-integrator idea as the tube comp's §B3 release, simpler version: activity builds over ≈ 500 ms of GR > 0.5 dB, decays over ≈ 2 s of none). Bounds are hard: effective release never faster than 40 ms (faster audibly distorts low frequencies — gain moving inside a bass cycle) and never slower than 400 ms (slower audibly ducks the phrase after a peak).
- **Gain-trace smoothness law:** limiter gain reduction may never step. Release slew ≤ **30 dB per second** measured over any 50 ms window (the §B3/T3 bar, applied here), and no gain change attributable to the limiter may produce a sample discontinuity > −40 dBFS (the house no-click bar). A limiter that clicks or pumps while "protecting" the vocal has failed its only job.

### L2.3 Lookahead — and the latency cost, stated honestly

**Lookahead: 1.0 ms** (48 samples at 48 kHz; scale by sample rate — the parameter is a time, not a fixed sample count).

**What it costs, plainly:** NuVox's reported latency today is **1024 samples ≈ 21.3 ms at 48 kHz** (the FFT hop architecture). With the limiter **on**, the lookahead delay line is in the path, so reported latency becomes **1072 samples ≈ 22.3 ms at 48 kHz** — **+1.0 ms**, the price of catching the peak *before* it arrives instead of reacting after it has already clipped. There is no honest way to have lookahead brick-wall behaviour at zero added latency; anyone who claims otherwise is selling a clipper. With the limiter **off**, the lookahead leaves the circuit with it and reported latency returns to **1024 samples** — Victor: the processor must call the host latency update on the `limiterOn` toggle, in both directions, and the footer/README latency line (§9's corrected wording) must read the honest figure for the current state or state both: **"1024 samples ≈ 21 ms (limiter off) · 1072 samples ≈ 22 ms (limiter on) @ 48 kHz."** Criterion L6 tests that measured latency equals reported latency in both states. For Sonny's use (mixing/playback through PatchWork, not live monitoring of his own voice while tracking), +1 ms is inaudible and irrelevant — but it is printed, per the house honesty rule.

### L2.4 True-peak handling — 4× oversampled detection, the practical version

A sample-peak limiter is not enough: the peak *between* samples (what a DAC, a lossy encoder, or a downstream true-peak meter reconstructs) can sit **1–3 dB above** the highest sample on resonant material, so a limiter that holds samples to −1.0 dB can still hand the DAW an inter-sample peak at 0 dB or over. Since Sonny's ceiling promise is "never clips on the way out," the ceiling must be a **true-peak** ceiling.

**Decision: true-peak detection by 4× oversampling of the DETECTOR path only.**

- The detector inspects a 4×-oversampled copy of the (lookahead-delayed) signal and computes gain reduction against the oversampled peak; the gain itself is applied to the normal-rate audio. The main audio path is **not** oversampled end-to-end — no 4× EQ, no 4× anything else.
- 4× is the practical sweet spot in this JUCE build: it recovers inter-sample peaks to within ≈ 0.1–0.2 dB of the ideal true peak on vocal material, it is one `juce::dsp::Oversampling`-class stage on a detector side-chain (cheap next to the STFT the box already runs), and its filter delay is absorbed inside the 1.0 ms lookahead budget rather than adding latency of its own. 8× would buy a fraction of a dB of detection accuracy at double the detector cost — not worth it here, and Duke will not spec precision the verification tolerance (§L5, ±0.1 dBTP) cannot even resolve.
- **The stated safety margin:** because 4× detection still has that ≈ 0.1–0.2 dB of theoretical slack, the internal limiting target is **Ceiling − 0.2 dB** — the detector aims two-tenths under the knob value, so the *measured* output true peak lands at or under the ceiling Sonny set, not a hair over it. The knob tells the truth; the margin is how it keeps telling it. L1/L2 measure the rendered output with an independent ≥ 4× oversampled true-peak measurement and hold the output to **Ceiling + 0.1 dBTP** (measurement tolerance only) — in practice it should print at or below the ceiling.

## L3. Meter tap point — DECIDED: the output meter moves to POST-LIMITER

**The §8.3 stereo output meter reads the final signal AFTER the limiter.** This supersedes §8.1/§8.3's "after output gain" wording.

The reasoning is §8.1's own reasoning, carried one stage further: the meter's job is to show *what leaves the plugin*, because a meter placed before the last processing stage lies at exactly the moment it matters. The limiter is now the last stage. Post-limiter, the meter tells the whole truth in both directions:

- If the meter peaks at −1.0 dBTP with the limiter on at its default ceiling, that is the real delivered level — Sonny can trust it for his render levels.
- The meter can no longer show a clip the limiter already caught (no false alarm), and — the important direction — it can never sit calmly under 0 while the actual output clips downstream of it (no false reassurance).

Consequences Victor must implement with the move:

- **Ballistics unchanged** (§8.3 stands: short-term peak, fast attack, ≈ 300 ms release, −60 … +3 dBFS scale, peak-hold ≈ 2 s). The scale keeps its headroom above 0 because with the limiter *off* the output can still clip, and the meter must still be able to show it.
- **The clip indicator now means "the delivered output clipped."** With the limiter on and working, it should effectively never latch — and if it ever does latch with the limiter on, that is a limiter failure (L1/L2 territory), not a level warning. With the limiter off it behaves exactly as §8.3 specified. O2/O5 are read against the post-limiter tap from now on.
- The meter remains **display-only** and must not affect the audio path in any way (the O2 principle; L3's transparency render doubles as the check that the limiter + meter chain adds nothing when it isn't limiting).

## L4. Interaction notes — and the UI addition

**Placement recap:** the limiter sits **after output gain** — after *everything*. EQ boosts, compressor makeup and the output knob all feed into it; nothing feeds out of it except the meter tap and the output.

**For the README / UI help text, print these two plain sentences (Duke's wording, do not paraphrase away the point):**

> "With the limiter on, turning Output up doesn't make the vocal louder past the ceiling — it just pushes harder into the limiter. If the LIM light is on a lot, the vocal is being held down: turn Output (or the EQ boost) down until the light only flickers on the loudest peaks."

**What Sonny watches — one new indicator in the Output column (§9 amendment):** a small **"LIM" indicator** beside the stereo meter that lights whenever limiter gain reduction exceeds **0.1 dB**, with a short hold (≈ 300 ms) so brief catches are visible, plus a tiny numeric **peak-GR readout** under it (highest limiter reduction in the last ≈ 2 s, same hold behaviour as the meter's peak-hold, resetting with it). Display-only, gold when lit (it is working, not failing — red is reserved for the actual clip light). No limiter graph, no GR meter bar: a light and a number are what a guard rail needs. The Output column (§9 item 6) therefore holds, top to bottom: **Output Gain knob → Limiter on/off toggle + Ceiling knob (medium) → stereo meter with the LIM indicator beside it.** The column may widen slightly (≈ 130 px) to fit the ceiling knob without crowding; the panel's left-to-right = chain-order rule is untouched, because the limiter lives *inside* the Output column, after the gain knob, exactly where it sits in the chain.

**One interaction worth stating in the spec, not just the README:** with the limiter on, the output gain's *effective* top end changes meaning. Below the ceiling, Output works exactly as §8.2 says. Above it, extra output gain buys no extra delivered level — it buys extra limiting. That is correct safety-limiter behaviour, and the warning above exists so Sonny reads a constantly-lit LIM light as "too much level earlier in the chain," never as "the limiter is doing something wrong."

## L5. Verification criteria — L-series (added to §10; Duke will test against these)

Same house rule as §10: **[bench]** and **[real]** both required; **a bench pass with a real-input fail is a FAIL.** Note on numbering: §10's existing latency row is labelled "L" (Latency honest) — it is **renumbered L0** and its bar is updated by L6 below; the L-series here is the Limiter series. "True peak" in every row means measured on the rendered output with an independent oversampled (≥ 4×) true-peak meter, never the plugin's own detector reading — the box does not grade its own homework.

**Test material (in addition to §10's):** a **hot bench** — the §10 voice bench driven deliberately hot end-to-end: EQ Band 4 **+9 dB** and Band 5 **+6 dB**, Comp on at the §6.2 preset with Makeup **+6 dB**, Output Gain **+6 dB**, so the pre-limiter signal peaks **≥ +4 dBFS** on phrase peaks while pauses sit at normal level; plus a **transient bench** (short full-scale-approaching percussive bursts and a 1 kHz tone burst train) for overshoot measurement; plus the standard voice bench at normal levels (peaks ≤ −6 dBFS) for the transparency rows.

| # | Criterion | Type | Pass bar |
|---|---|---|---|
| L1 | **Nothing passes the ceiling — hot bench:** hot bench rendered with limiter on, at Ceiling **−1.0 dB** and again at Ceiling **−3.0 dB** (separate renders) | bench | measured **true peak of the rendered output ≤ Ceiling + 0.1 dBTP** in both renders (and sample peak ≤ ceiling likewise); pre-limiter peak printed alongside (must show ≥ +4 dBFS, proving the render was actually hot — a "pass" on a quiet render is void) |
| L2 | **Nothing passes the ceiling — transients + real input:** (a) transient bench at Ceiling −1.0; (b) the Nov 29 file (and any new raw take) rendered through the full chain at working settings with Output pushed **+6 dB** to force limiting on peaks | both | (a) true peak ≤ **−0.9 dBTP**, no single-sample overshoot above ceiling at any burst onset; (b) true peak ≤ **−0.9 dBTP**; limiter peak-GR on the real render printed (expected ≈ the amount by which the unlimited render would have exceeded the ceiling, ± 1 dB — the arithmetic must close) |
| L3 | **Transparency at normal levels — no limiting, no change:** normal-level voice bench (all peaks ≥ 1 dB below ceiling), limiter on at default ceiling vs limiter off, renders aligned for the lookahead latency difference | bench | limiter **gain trace flat: GR = 0.0 ± 0.05 dB for the entire render** (no phantom limiting, no detector chatter); aligned renders **sample-exact (max abs diff = 0)**; pause RMS (50 ms windows) **std < 1.5 dB** — the criterion-5 no-pumping bar, restated for the limiter: at levels where it should do nothing, it measurably does nothing |
| L4 | **Off = fully out of circuit:** limiter off, all other controls at extremes (Output +24, EQ boosts maxed, Ceiling at −6.0), voice + hot benches | bench | render **sample-exact (max abs diff = 0)** vs the same chain built/rendered with the limiter stage absent, after host latency compensation; reported latency back to **1024 samples** (the lookahead left with it — see L6). Off means *gone*, not merely idle |
| L5 | **No pumping / no distortion while actually limiting:** hot bench, limiter on at Ceiling −1.0 (the L1 render), pauses and sustained passages analysed | bench | in pauses, gain recovers fully to **0.0 ± 0.1 dB GR** between phrases (no held-down floor); pause RMS std **< 1.5 dB**; GR trace shows **no periodic swing > 1 dB peak-to-peak** locked to the release (the T5 breathing bar); THD on a sustained 100 Hz + 1 kHz two-tone segment held at ≈ 3 dB GR rises **≤ 1 percentage point** vs limiter off at matched level (the release floor of 40 ms doing its job); no clicks — gain-attributable sample discontinuity **≤ −40 dBFS** |
| L6 | **Latency honest, both states:** measured vs reported latency, limiter off and limiter on | bench | **1024 samples** measured = reported with limiter off; **1072 samples** measured = reported with limiter on (at 48 kHz; both scale correctly at 44.1 / 96 kHz — spot-check one other rate); toggling `limiterOn` in a host harness updates the reported latency without a reload. The §10 L-row bar ("measured = reported") now has two correct answers instead of one, and both are required |

**State/UI checks (bench, quick), added to §10's list:** `limiterOn` and `limiterCeiling` save and restore exactly through host state; the LIM indicator lights iff measured GR > 0.1 dB during the L1/L2 renders and stays dark through the whole L3 render; the post-limiter meter's peak-hold on the L1 render reads the rendered file's measured true peak within **± 0.5 dB** (the O5 bar, now at the new tap point).

**Regression note:** O1 ("output stage transparent at 0 dB") is now read as: output gain at 0 dB **and limiter off**, sample-exact as before — plus L3 covers the limiter-on-at-normal-levels case. No §10 bar moves down because a stage was added after it.

## L6. The honest line

**A safety limiter is a guard rail, not a mixing tool:** it exists to catch the one moment everything upstream stacked up too hot — if it is working constantly, the fix is never "more limiter," it is less level earlier in the chain, and a vocal that leans on it all the way through will sound held-down and lifeless no matter how clean the ceiling is; **set your levels so the LIM light only flickers on the loudest peaks, and let your ears, not the guard rail, decide how loud the record is.**

---

— Duke (Sound), Dec 7, 2026. *Second addendum to the v1.1.0 upgrade spec — spec only, no plugin code written. Victor builds (limiter last in the chain, meter post-limiter); Duke verifies (L1–L6 join §10, L0 latency updated); Sonny's ear decides.*
