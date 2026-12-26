# Changelog

All notable changes to StruckGaussian. Versions follow the git tags; the format is
[Keep a Changelog](https://keepachangelog.com/).

## [Unreleased]

### Changed

- The editor's knobs are flat: a solid cap with a pointer, and a ring in the panel's colour that
  shows the value. On Pitch, Centre, Stretch, Focus Ctr, Ring Pitch and the Expression knobs the
  ring fills from the neutral value (9 for Stretch, 0 for the others), which has a small mark at the
  top.
- Centre and Focus Ctr have 0 at the top of the knob, so the two halves turn at different rates.
  Their ranges, presets and automation are unchanged.
- Modes, Seed and Stretch turn in whole steps, and a click of the wheel is one step. Stretch has a tick at each.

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
