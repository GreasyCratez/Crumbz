# Crumbz

![Crumbz](docs/screenshots/crumbz.png)

An 8-bit converter box for Akai MPC standalones, by GreasyCratez. Modelled on the OTO Machines Biscuit: audio is driven
into a diode clipper, turned into eight bits at a clock you can drag down to 250 Hz, taken apart bit by bit, turned back
into sound and run through a resonant filter. All DSP and artwork is our own; no code, samples or graphics from the
hardware or its plug-in version are used.

## The box (left side, always there)

- **DRIVE**: level into the clipper and the converter, off to +15 dB. The loss or gain is made up behind it.
- **CLOCK**: the converter's sample rate, 250 Hz to 30 kHz. There is no filter in front of it, so a low clock folds the
  highs back down: that is the sound.
- **NAKED / DRESSED**: the dry and the converted signal.
- **FREQ / Q / FILTER**: 12 dB per octave, low pass, band pass or high pass.
- **The eight keys**: one per bit, 1 = LSB (smallest), 8 = MSB (largest). Tap: On, Flip, Mute, On ... Flipping the big bits
  folds and tears the wave, muting the small ones makes it coarse. **BIT SET** picks one of 15 patterns instead of the keys
  (Sand, Grit, 5 Bit, 3 Bit, 1 Bit, Fold, Tear, Split ...); turn it to Manual to use the keys.

## The Brain (right side and display; BRAIN switches all of it)

All of these can run at once.

- **WAVE**: eight shapers: Rectify (octave up), Alt Rect (octave down), Bat Fuzz, Fifth, Swap (nibbles swapped), and three
  that track your pitch: Saw, Lo Saw, Lo Square. BLEND, and ENV, which lets your playing open the filter.
- **PITCH**: an 8-bit pitch shifter: -2 Oct, -1 Oct, -Fifth, Detune, +Minor 3, +Major 3, +Fifth, +1 Oct; SPREAD detunes
  left against right.
- **DELAY**: echoes kept in eight bits, free or in note values, feedback up to endless. MEMORY = 3 kB gives it so little
  room that long times slow its clock and the echoes get grainier.
- **VIBRATO**: rate and depth. **TOUCH**: an envelope filter, opening or closing. **TUBE**: a warm stage in front.
- **STEP**: up to eight filter settings played in time (Forward, Alternate, Random or Freeze; 1 bar to 1/96, swing,
  glide). Drag the bars on the display; the STEPS page has Freq, Q and type for each.
- **Tempo** comes from the MPC, or from TAP (Sync = Tap). Without a running MPC clock the steps run by themselves.
- **WIDTH** runs the right converter's clock slightly faster, so mono comes out stereo.

## Pages

WAVE, DELAY and STEP are the same box with different right-hand columns and display. STEPS, MORE (touch, tube, tempo, output)
and **BENT**, our addition: the converter board after a circuit bender: Loop (output into input, only while you play),
Crystal (drifting clock), Cross (data lines swapped), Sag (starved supply), Stick (missed ticks), Bus (old codes left on the
data lines), Core (Stock / Nibble / Twin) and BEND, which switches it all in.

Q-Links follow the columns, top to bottom. 33 programs, from Fresh Crumbz (the plain box) to three Bent ones.

## Install

Copy the folder `GreasyCratez - VST - Crumbz` into a `VST2 Plugins` folder at the top of an MPC drive. The MPC must run
MPC OS 3.10.1 or later with External plugins enabled (Preferences → Enhancements (Beta) → Enable Enhancements and
External Plugin Support).

On an **MPC Sample** it runs as a Knob FX (firmware 1.4.0 or later; MIDI Config → Dev Enhancements (Beta), then Custom
Plug-In Support), installed through its microSD card in SD Card Access mode. The six knobs there: DRIVE, CLOCK, NAKED; with
SHIFT: FREQ, Q, BIT SET.

## Status (2026-12-19)

- Built for arm32 + arm64 + this PC. DSP tests, stress test, host_sim, level_check (programs within -3.6 .. +1.9 dB of
  the input), wet_check (0 FAIL, 13 WARN: mostly compressing programs that lift quiet input, and echo programs that keep
  less dry), validator, logo, Knob FX, preset and preview checks pass on the PC.
- Tested on an MPC Key 61 (MPC OS 3.11.0.12, 2026-12-19; see `tested.json`). CPU there has not been measured: this PC runs everything at once at about 75x real
  time; expect several times that load on the MPC's ARM core.
- Several details are our own reading, because they are not published: the filter's Q range, the shapers' exact curves and
  the clipper's values. See [docs/DESIGN.md](docs/DESIGN.md).
- Not implemented: MIDI control from the hardware's chart (the MPC's Q-Links and MIDI Learn do that).

## Build

From the SDK root: `python plugins/Crumbz/tools/build_all.py` (DSP tests, native build, skin, arm32 + arm64, host_sim,
zip). The 3D plates in `tools/chassis/` come from `tools/render_box.py` (Blender 5). Demos of every program: build
`tests/render_demos.cpp` (see its header) and run it.

## Contact

Found a bug? Open an issue here with the plugin version, your MPC model and MPC OS version.
Anything else: [support@greasy.wtf](mailto:support@greasy.wtf). New releases and announcements:
[Discord](https://greasy.wtf/discord). Made something with it? We love being tagged:
[X @GreasyCratez](https://x.com/GreasyCratez) · [Instagram @greasy.wtf](https://instagram.com/greasy.wtf) ·
[Reddit u/GreasyCratez](https://www.reddit.com/user/GreasyCratez/),
or post it in #show-and-tell on [Discord](https://greasy.wtf/discord).
All GreasyCratez plugins: [greasy.wtf/cratez](https://greasy.wtf/cratez).

## Licence

MIT, Copyright (c) 2026 GreasyCratez. Fonts in `tools/fonts/` are under their own OFL / free licences (files beside
them). The DSP is our own (no third-party code). "OTO Machines", "Biscuit" and "Softube" are named in these documents only to
say what Crumbz is modelled on; they are not used in the plugin's name, skin or programs.

## Changes

* **0.1.0** (2026-12-19): first public release.
