# Changelog

All notable changes to StruckGaussian. Versions follow the git tags; the format is
[Keep a Changelog](https://keepachangelog.com/).

## [Unreleased]

## [0.9.6] - 2027-01-01

### Changed

- The editor's knobs are flat: a solid cap with a pointer, and a ring in the panel's colour that
  shows the value. On Pitch, Centre, Stretch, Focus Ctr, Ring Pitch and the Expression knobs the
  ring fills from the neutral value (9 for Stretch, 0 for the others), which has a small mark at the
  top.
- Centre and Focus Ctr have 0 at the top of the knob, so the two halves turn at different rates.
  Their ranges, presets and automation are unchanged.
- Modes, Seed and Stretch turn in whole steps, and a click of the wheel is one step. Stretch has a tick at each.
- **Hardness turns up for a harder mallet**: 1 is now the hardest, brightest strike and 0 the
  softest, the other way up from before. Saved patches and host projects from before load sounding
  as they did; host automation of Hardness recorded before this plays inverted.
- **The factory presets are louder, most with a harder mallet**: most by up to about 10 dB, since they were
  much quieter than the other synths' and their strikes were soft. Init, the default patch, is one of
  them, so the default Level is now 1.77 (it was 0.50) and the default Hardness 0.88. A firm note now
  reaches its voice's soft ceiling, which rounds off up to 4 dB of its strike. Projects and saved patches keep the
  values they were saved with.
- Chorus Unison, Octave Shimmer and Sub Shimmer are quieter than before (Chorus Unison and Sub
  Shimmer by 7.5 dB, Octave Shimmer by 2.5 dB): their sound is a few nearly pure
  tones, and chords of them at the other presets' level were audibly rounded off by the soft knee.
- The output is 6.0 dB quieter, to leave more room for chords.
  Saved projects and patches come out 6.0 dB quieter too.
- The output's soft knee starts at about −3 dBFS (it was −6), so loud chords are rounded off less.
  Each voice's own ceiling still starts at −6 dBFS, so Ring Fb driven hard rounds off as before.
- Wood Cluster rings a little longer: Decay 0.8 s (it was 0.5) and Damp 1.2 (it was 1.8).

### Fixed

- A ringing note keeps its level when its pitch moves (a bend, a glide or the Pitch knob). It could
  get up to 4 times louder two octaves down.
- A mode dropped by the Modes knob is cleared. It used to come back, frozen, when the count went up
  again.
- Very low, long-ringing modes could run away and break the sound. They are now stable at every
  pitch and decay.
- A numerical fault (a NaN) in the modes, the ring mod or the output stage now gives silence for a
  moment, and the sound starts again. It used to silence the synth until it was reloaded.
- A note that takes over a sounding voice now starts on time, whatever the buffer size, after a 5 ms
  fade of the old note, and nothing of the old note carries into it. A release that arrives during
  that fade is no longer lost. When every voice is already being taken over, the newest note wins.
- All Sound Off and a host reset fade the sound out instead of clicking, and leave nothing of the
  old note in the next one.

## [0.9.5] - 2026-12-24

### Fixed

- Linux: the VST3 could crash its host when its editor was opened a second time (in REAPER,
  clicking the plugin's name in the FX window does this). The CLAP and the macOS builds were not
  affected.

## [0.9.4] - 2026-12-24

### Added

- The editor's header shows the version; a build off a release's tag adds its commit.

## [0.9.3] - 2026-12-19

### Fixed

- macOS: after the editor was dragged to a display with a different scale (a Retina and a
  non-Retina screen), it kept its old look until clicked. It now redraws once the move settles.
- macOS: on a Retina display the editor could open at a quarter of its area, undoing the size
  the host gave it.

## [0.9.2] - 2026-12-08

### Added

- Ten factory presets, for what the first nine left out: the Noise strike, Stretch, Keep Fund off,
  Mono with glide, Wall-Clock contact, Ring, and pressure and timbre (Bent Bars, Felt Cluster,
  Glide Bowl, Log Drum, Noise Plate, Pressure Glass, Ring Fifth, Stretched Bell, Sub Shimmer,
  Unmoored).

## [0.9.1] - 2026-11-26

### Added

- VST® 3 and, on the Mac, AUv2 in the download, beside the CLAP.

### Changed

- Help opens the help page in a window of the plugin's own, not in the web browser. Nothing is
  written to the temp folder, and on Linux no web server runs in the host any more.

## [0.9.0] - 2026-11-14

First public preview.

### Added

- StruckSynth with its object's modes drawn as a Gaussian cloud around the note: one Width knob from
  a chorus on one pitch to a wide clang.
- A seed makes a preset's cloud repeatable, or a new cloud on every note.
- MIDI 2.0 notes taken directly, so a Pitch 7.9 note plays its exact pitch; MPE and CLAP note
  expressions too.
- CLAP plugin for Linux (x86-64) and macOS 26 or later (Apple Silicon).

VST is a registered trademark of Steinberg Media Technologies GmbH.
