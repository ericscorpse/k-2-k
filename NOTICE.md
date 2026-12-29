# Licence and attribution

**K_2_K is licensed GNU AGPL v3** (see `LICENSE`), because it is built on an emulator released under that licence.

## What is whose

The emulator in `src/` is **[K2000 Reborn](https://github.com/rommix0/kurzweil-k2000-reborn)** by rommix0 (GNU AGPL v3), at commit
`c51952db0485116f01db5529a226683d48ea6c0d`: the 68000, the sample chip, the DSP chips, the effects unit, the display and the disks.
Its desktop app, plugin, tools and tests are left out. Changed here, 2026-12-29:

- `src/calvin/calvin.cpp`, `src/k2/machine.cpp`: a stereo sample's second voice now starts with its first.
- `src/k2/lcd.cpp`: the display's commands that set and clear one pixel.
- `src/k2/machine.cpp`, `src/k2/machine.h`, `src/k2/sampler.h` (new): the sampling option's board, fed from the MPC's inputs, and the
  panel interrupt that ends a recording.

The layer for the MPC's screen, touch, pads, audio and MIDI in `mpc/k2_app.cpp` comes from
[Soniq Sixteen Plus](https://github.com/ericscorpse/soniq-sixteen-plus) (GNU GPL v3, `LICENSES/GPL-3.0.txt`), by Corpsesoniq.

Made for this project, by Corpsesoniq: the rest of `mpc/`, the launcher folder, and `factory/`: the 199 programs and every
waveform behind them, calculated by the scripts there. No sample or program of anyone else's is in them.

## Fonts

- Roboto (the panel's lettering, drawn into the skin), SIL OFL 1.1: `LICENSES/OFL-Roboto.txt`.
- DejaVu Sans Mono (the text at the bottom, drawn into the skin): `LICENSES/DejaVu.txt`.
- `mpc/lcd_font.bin` is the public domain "Fixed" 5x7 of the X Window System, with M, N, W, m and w redrawn wider, in place of the
  display's own character ROM.

## Kurzweil

No Kurzweil code or data is in this repository or in any release. The operating system, effects and setup ROMs are read at run
time from files you supply yourself. Not affiliated with Kurzweil or Young Chang; their names and "K2000" are used only to say
what is emulated.

## Artwork

The panel plate is Corpsesoniq's own.
