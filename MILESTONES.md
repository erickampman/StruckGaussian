# StruckGaussian milestones

Cloned from StruckSynth (c59add0) on 2026-10-25; M1-M4 and the mode-cloud experiment below are StruckSynth's,
inherited with its history.

## M5: The mode cloud
The object is always a Gaussian cloud of modes (src/Module/ModalCloud.hpp, from tools/cloudlab, whose README has
the measurements). Decided 2026-10-25:
- Material is gone. Object panel: Pitch, Centre, Width, Modes, Seed, Reseed, Keep Fund, Stretch. Decay and Timbre as in
  StruckSynth. Unreleased, so the cloud's parameters sit in panel order rather than appended.
- Centre is octaves above the played note: 0 (the default) centres the cloud on the note. Width 0.002-3 octaves
  (log), default 0.5. Modes default 16.
- Seed (1-100) is stored in the preset: one seed is one object. Reseed Per Note draws a new cloud at every note-on
  (a counter shared by all voices, so chords differ too); Off plays the Seed's cloud, the same one cloudlab draws.
- Keep Fund (default Yes): mode 0 is the note's fundamental.
- Trim: the strike is scaled by Bar's in-phase peak at the defaults (2.1181) over the bank's, so Modes, Width and
  Centre don't change the level of the hit (cloudlab: 1.20 peak at 4, 16 and 64 modes, against 0.22-0.88 untrimmed;
  about 2 dB over Bar). It scales the input, so a moving trim never changes a ringing note.
- ModalBank gained modeAmplitude() for the trim (and later setPositionWeighting()); the other synths' copies don't
  have them yet.
- Loudness curve (Focus), replacing the damp bell's three knobs, which went from the Decay panel to Timbre as Focus,
  Focus Ctr, Focus Wid. The cloud's Gaussian places the modes; Focus shapes how loud they start. Focus morphs each
  mode's amplitude from 1/sqrt(ratio) (0, the default) to a Gaussian in octaves, peaked at Focus Ctr (default 0 = f0)
  with width Focus Wid (0.05-3 octaves, log, default 0.5): amp = (1/sqrt r)^(1-F) * gauss^F. The damp bell stays
  in ModalBank, off.
- The spectrum's bar height is each mode's starting amplitude (ModalBank::modeAmplitude); opacity is its decay time.
  Its axis is centred on f0 and reaches the furthest mode either side, so the f0 line stays put as Width moves.
- Isolation (2026-10-25, after the pitch was heard moving with Width):
  - Clouds are recentred: the drawn values are shifted to average 0, so the mean log-ratio is exactly Centre for
    every seed, and Width spreads modes symmetrically about it. Raw draws had drifted the cloud off Centre in
    proportion to Width (seed 3, 25 modes: -103 cents at Width 0.2). A recentred draw outside 1/16..120 is dropped.
    Clouds no longer match the StruckSynth cloudlab renders.
  - Strike Pos, Brightness and Tmb>Pos removed. Both knobs moved the loudness peak, Focus's job: Strike Position's
    |sin(pi*ratio*pos)| assumes a string's mode shapes, which a cloud lacks (near 0 it is a steep upward tilt).
    ModalBank gained setPositionWeighting(), off for the cloud; Brightness stays at 0 in the engine.
  - With Keep Fund on and Focus Ctr 0, f0 is the loudest mode at every Width (seed 34, Width 0.2-1). With it off,
    the loudest mode is the draw nearest the Focus peak, which moves away as Width grows (+19 to +93 cents).
- [x] Cloud generator, host parameters, panel, Init preset; the spectrum shows the Seed's cloud with a line at the
      fundamental (f0), since a cloud has modes below it too
- [x] ss-bend: Seed / Reseed test; the bend and expression tests now use the cloud's kept fundamental
- [x] ctest 12/12; clap-validator 35 pass, 0 fail
- [x] By hand: Object (eight controls), Timbre (three: Focus) and Expression (two) checked by eye (2026-10-25)
- [x] By hand: played in StageHand (2026-10-25)
- [x] Presets: StruckSynth's four material presets replaced by eight cloud presets (2026-10-25), designed from the
      cloudlab measurements, one per kind of sound: Chorus Unison (a unison-narrow cloud on f0), Octave Shimmer (f0 and
      a chorused octave), Focused Glass (wide cloud, narrow Focus on f0), Halo (48 modes, a broad Focus), Dark Gong
      (centred half an octave under, long low modes), Clang Cluster (1.5 octaves up, bright), Wood Cluster (10 modes,
      short and damped), Never Twice (Reseed Per Note). Rendered through cloudlab at C2/C4/C6: peaks within 2.6 dB of
      each other; Dark Gong's T60 5-6 s after narrowing (the first draft rang 18 s, low modes to 38 s)
- [x] By hand: presets listened to (2026-10-25)
- [x] Help page and README describe the cloud (2026-10-25): Object, Timbre (Focus), Decay (modes below the note
      ring longer), the spectrum, the presets, tips and troubleshooting. help.html regenerated from help.md, with
      real tables (the old converter left them as text)
- [x] A strike's first block was wrong, two bugs inherited from StruckSynth (same probe there):
      - The bank read its pitch at the block's first sample, where the Slew (0.21 oct a sample at its fastest) has
        barely left the voice's previous pitch: the whole first block rang at the old note, then retuned (C5 after C4
        started near 281 Hz; a voice's first note started from A440). It reads the block's last sample now.
      - Final's level smoother started every voice at 1, not Level, so a voice's first note was 1/Level louder for
        ~20 ms (+3 dB at the default 0.7). It starts at the first block's values now.
      ss-bend checks both. The other synths had one or both, fixed the same way (2026-11-01)
- [x] macOS: build, auval (aumu StGa nLKL) (2026-11-01)

## Experiment: ring mod (2026-10-26)
A sine at the note, ring modulating each voice, its product added to the struck sound (src/Module/RingMod.hpp).
- [x] Ring (0-1) and Ring Pitch (-4..+4 oct, from the note with bend, not the Pitch transpose). Added, not crossfaded:
      the struck sound keeps its level. Free-running phase, reset only on voice allocation, so a re-strike can't click
- [x] Ring Fb (0-0.98): the last output sample, clipped to +-1, fed into the ring mod too, so sidebands run on in
      steps of fRing. Capped short of the pole at 1 (above it the loop grows to the clip and outlives the note)
- [x] The spectrum draws the sidebands: one pair from Ring, the series from Ring Fb, solved per mode as a tridiagonal
      system (the slow-signal formula x(1 + L sin)/(1 - F sin) overstates high modes once F nears 1: the one-sample
      loop low-passes). Matches a simulated loop until the clip engages. Binned one bar per pixel column; aliases
      drawn where they fold
- [x] Panel: 1080x780; Strike and Ring two rows deep on the top row, beside the spectrum; Global stacks Voices and MPE
- [x] Factory presets set the ring params to 0. Fixed on the way: the preset loader crashed while PresetKeys lacked
      rows for new params; a static_assert now catches a missing row
- [x] By hand: listened to; Ring Fb's clip at loud levels heard and judged (raise it, or tanh). 2026-11-01: not harsh,
      but loud notes take the output past 0 dBFS; the clip is on the fed-back sample only. Left: Level, or tame the output.
      2026-11-07, tamed (ReleaseUMP R2-26): a soft knee (src/Common/SoftKnee.hpp: unchanged to -6 dBFS, then
      0.5 + 0.5 tanh, never past 0 dBFS) replaces each voice's hard ceiling in FinalModule (scaled to its clip level),
      and runs again on the summed output in plugin.cpp. ss-clap checks the curve, a loud Ring Fb voice (peak under
      1, not flat-topped: the hard clip left ~5000 samples at the peak) and a loud chord

## Save and Load (2026-10-27)
- [x] Save / Load in the header write the patch as the factory presets' JSON and read it back (src/UI/PresetFile.hpp),
      through DPF's file dialog; MPE left out, loaded values clamped to each param's range. Fixed on the way: the
      dumper wrote no Ring section. ss-presetfile checks the round trip, every factory preset, and non-presets
- [x] AUv2: clap-wrapper gives no timers and (unpatched) never calls gui show(), so the UI's idle never ran and DPF never
      collected the dialog's result. The GUI now runs its own main-run-loop timer when the host has none, started at
      set_parent; the home folder comes from the account, not the sandboxed $HOME; failures show in the Preset menu
- [x] By hand on macOS (2026-10-27): Save and Load in Logic Pro (AUv2) and StageHand (CLAP)
- [x] By hand on Linux (2026-11-01): Save and Load (DPF's own dialog)

## Tests
- all: cmake --build build -j && ctest --test-dir build --output-on-failure

## M1: Core struck-resonator synth
- [x] Strike exciter: Mallet / Noise burst, hardness, velocity → level / hardness, contact mode
- [x] ModalBank: up to 64 modes, material presets, stretch, T60 decay, damp tilt+bell, strike position, brightness, stereo spread
- [x] PitchConverter + Slew (glide); poly/mono with legato note stack
- [x] Expression panel: Pressure→Decay, Timbre→Damp Tilt, Timbre→Strike Position
- [x] Factory presets baked in; DPF/NanoVG UI

## M2: MIDI 2.0 and MPE port
- [x] Raw CLAP entry point (DPF as GUI only, MIDI 2.0 dialect available)
- [x] Per-note UMP decode; note matching on note + channel + group; RC 7 bend range; Pitch 7.25
- [x] CLAP note ids; note expressions (tuning as Pitch 7.25; pressure/brightness decoded)
- [x] `CLAP_EVENT_NOTE_END` after ring-out; voice-info extension
- [x] MPE lower zone: RPN 0 bend range, released-note control freeze, MPE on/off switch
- [x] Pressure and Timbre (CC 74) as per-note modulation sources
- [x] MIDI 1.0→2.0 Min-Center-Max upscale; MIDI 2.0 velocity-0 note-on treated as note-on
- [x] All Notes Off (CC 123) and All Sound Off (CC 120), per channel
- [x] Linux CI (Ubuntu gcc + clang with -Werror)

## M3: VST3 / AUv2 via clap-wrapper
- [x] VST3 (macOS + Linux) and AUv2 (macOS, `aumu StSy nLKL`) through clap-wrapper v0.16.0, wrapping the same CLAP
- [x] VST3 note expressions: Tuning + Brightness offered via `CLAP_PLUGIN_AS_VST3` (Pressure as before)
- [x] clap-wrapper AUv2 GUI patch carried in `patches/` (calls `gui->show()`, which starts the render timer)
- [x] Validated on macOS (Xcode 26.3, Ninja, 2026-10-21): ctest 12/12; clap-validator 35 pass, 0 fail;
      auval passes; Steinberg's VST3 validator 47 pass, 0 fail (lists Tuning + Brightness)
- [ ] By hand: GUI, notes, automation and state recall in Logic (AUv2), REAPER (VST3 + AUv2), Bitwig (VST3) (Logic done 2026-11-01);
      Bitwig per-note Tuning in the VST3
- [ ] Linux: VST3 build in CI; not yet loaded in a Linux host

## M4: Later
- [x] Pitch 7.25 as persistent per-key tuning table (CLAP tuning stays per-note)
- [x] Move onto the DPF fork (erickampman/DPF) with own DGL_NAMESPACE (2026-10-23)
- [x] Raise the output's soft knee from −6 to about −3 dBFS (2026-12-31): chords of the presets made of
  a few nearly pure tones (Chorus Unison, Octave Shimmer, Sub Shimmer) sat in the knee long enough for its
  rounding to be heard; those three were also lowered 6 dB. Only the summed output's knee moved (0.7, as
  StruckSynth and StruckRoom): at 0.7 each voice's ceiling all but flattened Ring Fb driven hard (the
  ss-clap rounding test failed, 23 samples at the peak), so it stays at 0.5. Measured against no knee, C-major
  chords at velocity 100 come out 11 dB cleaner than with the old knee in Chorus Unison and 15 dB in Sub
  Shimmer, but only 1 dB in Octave Shimmer, whose chord peaks about +4 dBFS before the knee
- [ ] Chord strikes sum in phase (2026-12-31): a three-note chord at velocity 100 peaks about 9 dB above one
  note (Init: +10.6 dBFS before the knee, against +1.4), so in most presets a chord's strike goes well into
  the knee whatever its height; the dense presets hide it. Tame it before the voices are summed (as
  StruckSynth's M4 item), or set the presets' Level for chords rather than single notes

## Experiment: mode cloud (2026-10-25)
- [x] `tools/cloudlab`: offline renderer, the object's modes drawn from a Gaussian (log2 ratio ~ Normal(mean, sigma)
      in octaves, fundamental kept by default, amplitude 1/sqrt(ratio), seeded and the same on every platform),
      fed to the plugin's own ModalBank. Sweeps of sigma, mean, count and seed at C2/C4/C6, measured; decisions and
      findings in `tools/cloudlab/README.md`. No plugin, parameter or UI change.
- [x] Listened to (2026-10-25): worth keeping, as its own instrument rather than a series in the other synths'
      ModalGenerators.hpp. That is StruckGaussian (M5 above); the generator is `src/Module/ModalCloud.hpp`

## Stability (2026-12-27)
The review, its evidence and its limits: [STABILITY.md](STABILITY.md).

### Fixes
- [x] `ModalBank`: coefficients and state in `double` (2026-12-27). About 30% more CPU in the bank, 0.14% of a core for 64 modes at 48 kHz
- [ ] Compare the presets by ear, before and after
- [x] `FinalModule`: a non-finite sample becomes silence and empties the DC blocker; a reset procedure empties it too (2026-12-27)
- [x] `ModalBank`: each ringing mode's amplitude and phase carry over a retune, as in StruckKit, and a mode dropped from the count is cleared (2026-12-28)

### Unit tests
In `test/pm_stability_test.cpp` (ctest `pm-stability`). It fails on the 0.9.5 bank and output stage; the retune checks fail without the carry-over.
- [x] Poles: for 0.1 to 40 Hz, T60 0.05 to 60 s, at 44.1, 48, 96 and 192 kHz, every `ModalBank` mode has both poles strictly inside the circle
- [x] Long ring: note 36, Stretch index 19, Width 3, T60 20 s, for 12 s at 48 kHz and 6 s at 192 kHz stays finite and ends quieter than it began
- [x] Factory presets: covered by the pole sweep, since the `double` bank is stable at every frequency and T60
- [x] Non-finite input: feed `FinalModule` NaN and infinity, then a sine; the output is finite throughout and the sine comes back
- [x] Retune: a ringing mode jumped down three octaves or up two stays within 2% of its level, one under vibrato within 3%, and a held note moved by the Pitch knob within 5%
- [x] Ring mod: feedback 0.98 for 10 s stays within its clip and dies away after the input stops
