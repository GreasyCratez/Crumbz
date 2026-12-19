# Crumbz: design notes

GreasyCratez recreation of the **OTO Machines Biscuit** (2009), started 2026-12-19 from the owner's picture of the Softube
plug-in version: "research it, understand it inside and out, plan it, execute it ... make this thing sound absolutely
amazing". Brief: `briefs/Crumbz-brief.md` (SDK root). The name is the builder's proposal, not confirmed by the owner.

## Sources

- OTO Biscuit owner's manual 1.2 (PDF, 2010): signal path, knob ranges, the Brain effects, the firmware 1.2 additions.
- Softube's manual for the plug-in version: control names, the step filter's modes and display.
- Reviews in Sound on Sound, MusicRadar (hardware and plug-in) and CDM: how it behaves and what people like about it.

Not published anywhere we found, so ours: component values, the filter's Q range and drive, the shapers' exact maths, the
vibrato's depth, the delay memory's size (we offer Big and 3 kB).

## Signal path (`src/crz_engine.h`)

in → tube (optional) → drive → diode clipper → [vibrato / touch / wave / pitch / delay, in the converter's own clock] →
8-bit ADC → bit switches → DAC → level make-up → multimode filter (knob, or the step sequencer) → Dressed, plus Naked → out

- **The clock is the instrument.** The converter runs at its own rate, at exact positions between our samples: each tick reads
  the input with a windowed sinc and each output step is band-limited (BLEP). So the images that a real unfiltered converter
  makes are there at exactly their ideal level, while the digital rubbish of a plain sample-and-hold is at -48 dB.
- The Brain works on the converter's ticks in eight bits, as in the hardware, so CLOCK moves its character as well.
- The bit patterns are levelled per pattern (within 1 dB), so a flip is a change of sound and not a jump in volume.
- Endless feedback holds its level for minutes: a slow governor sits in the delay loop and rests when little comes in.
- Filter cutoff moves are smoothed per sample; every step has its own Freq, Q and type.

Measured by `tests/dsp_test.cpp` (16 tests) and `tests/stress_test.cpp`; levels by the handbook's level_check and wet_check.

## Skin

Our own model, built and lit in Blender (`tools/render_box.py`): a dark steel box on the butcher-block desk with cream and
metal knobs, eight piano-like keys and round lit buttons. One plate per lighting state; `tools/make_skin.py` cuts the lit
parts out of the lit plates, so a lit key is the real key lit. Layout differs from the hardware on purpose: vertical
Q-Link columns at both sides, keys and display in the middle.

A key has three states and the MPC has no three-way button: three transparent Buttons lie on each key, each enabled only in
its own state (`IndexedEnabling/k/3`) and writing the next one.
