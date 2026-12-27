# StruckGaussian stability

Which parts of StruckGaussian can run away (output growing without limit, or turning into NaN), under what
conditions, and what is planned about it. Reviewed 2026-12-27 at `695b8a6`. The open work is in
[MILESTONES.md](MILESTONES.md), section "Stability".

## Summary

- **Can become unstable: yes.** The modal bank's lowest modes can have a pole outside the circle.
- Measured at default Pitch: note 36, Stretch index 19, Width 3, T60 20 s: NaN 7.5 s after the note at 48 kHz and 1.9 s
  at 192 kHz. Three of the four settings tried failed; note 60 with ordinary settings was fine.
- An earlier analysis found the factory presets safe at 48 kHz, and at 192 kHz unstable notes in **Dark Gong**
  (0 to 12) and **Log Drum** (0). Not repeated here.
- After a NaN, the instrument stays broken until the host reactivates the plugin.

"Unstable" here means a pole outside the unit circle, a feedback loop with gain above 1, or state that
grows although every fixed setting is stable. "Measured" means the project's own source was compiled and run;
"by reading" means it was not.

## The modal bank at very low frequencies

`src/Module/ModalBank.cpp` runs each mode as `y = g*x + a1*y1 + a2*y2`, with `a1 = 2 r cos(w)` and
`a2 = -r*r`. The design radius `r` is below 1, but the coefficients are stored as `float`. At a very low `w` the
two poles are so close to each other, and to 1, that rounding can split them into two real poles, one of
them outside the circle. The condition is `a1 + a2 > 1`; at exactly 1 a pole sits on the circle and the mode
doesn't decay.

A sweep of the real `ModalBank` (one mode, 0.1 to 40 Hz, T60 0.05 to 60 s) found unstable modes:

| Sample rate | Up to about | Fastest growth |
|---|---|---|
| 44.1 kHz | 1.2 Hz | 92 dB/s |
| 48 kHz | 1.3 Hz | 100 dB/s |
| 96 kHz | 2.5 Hz | 200 dB/s |
| 192 kHz | 5 Hz | 400 dB/s |

Below those limits the failure is patchy: it depends on how one frequency and T60 happen to round. Short
decays are safe (at 192 kHz it starts at a T60 of about 0.3 s, at 48 kHz at about 1 s).

**Reach in StruckGaussian.** This synth is the most exposed of the family. The mode cloud can draw modes down to 1/16
of the note's frequency, so a mid-low note at default Pitch already reaches the unstable region.

## NaN stays in the output stage

`src/Module/FinalModule.cpp` has a DC blocker (stable, pole about 10 Hz) and a limiter. The limiter bounds
large values, but NaN passes through it. The DC blocker comes first and keeps what it is given: an infinity turns
into NaN there one sample later, and a NaN never leaves. The module has
no reset procedure. One bad voice therefore silences or corrupts the whole instrument until the host
deactivates and reactivates the plugin, which rebuilds the voices. Measured: after the fault, `VoiceManager::reset()` and a new note at ordinary settings still gave NaN.

## Pitch moves on a ringing mode

A mode's two stored samples mean a different amplitude at a different frequency (roughly 1/sin w), so moving a
ringing mode down makes it louder. Measured: a jump from 220 to 55 Hz doubled the peak (0.71 to 1.49). Vibrato
of 3 to 8 Hz was swept over fundamentals from 4 to 200 Hz with T60 of 2, 10 and 60 s: it grew over 10 s in 35 of
16,758 combinations, all with a T60 of 10 s or more, worst at 4 Hz. Pitch is read once per block here from
bend and glide, so ordinary playing gives a level change rather than a runaway.

## Every recursive part

| Part | Verdict | Why |
|---|---|---|
| Modal bank modes | **Unstable at very low frequencies** | `float` coefficients; see above |
| Modal bank under pitch moves | Level jumps | State isn't rescaled on a retune |
| Final DC blocker and limiter | Stable, but keeps NaN | See above |
| Slew limiters | Stable | Bounded steps toward the target. They recover after a NaN input |
| Ring mod with feedback | Bounded | Feedback at most 0.98 and the returned sample is clipped to ±1 |
| Low-pass (`LPFilterModule`) | Not in the signal path | Instantiated, but `buildDefaultPatch()` never connects it. This copy applies Q to both stages, so it would thump harder than the other synths' if it were connected |

## Fixes proposed

1. `ModalBank`: hold `mA1`, `mA2`, `mY1` and `mY2` in `double`. In a scratch copy this left no pole on or outside the circle over the same sweep at 44.1, 48, 96 and 192 kHz. Measure the CPU cost and compare the presets by ear.
2. `FinalModule`: treat a non-finite input as 0 and clear the DC blocker's state; add a reset procedure that clears it too.
3. `ModalBank`: carry each ringing mode's amplitude and phase over a retune, as StruckKit's `retuneState()` does.

## Unit tests proposed

1. Poles: for 0.1 to 40 Hz, T60 0.05 to 60 s, at 44.1, 48, 96 and 192 kHz, every `ModalBank` mode has both poles strictly inside the circle.
2. Long ring: note 36, Stretch index 19, Width 3, T60 20 s, for 12 s at 48 kHz and 4 s at 192 kHz stays finite and ends quieter than it began.
3. Factory presets: every note of every preset has only stable modes at 48, 96 and 192 kHz.
4. Non-finite input: feed `FinalModule` NaN and infinity, then a sine; the output is finite throughout and the sine comes back.
5. Retune: a ringing mode moved down two octaves, and one under vibrato, never exceeds its struck level by more than a set margin.
6. Ring mod: feedback 0.98 for 10 s stays within its clip and dies away after the input stops.

## Limits of this review

- Sweeps sample the settings; they don't prove every combination safe.
- The builds were Apple clang on arm64. Rounding, and so the exact notes that fail, can differ with another
  compiler, with fused multiply-add, or on x86.
- The ring mod was checked by reading, not run.
