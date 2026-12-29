# K_2_K

A **Kurzweil K2000** emulator as a stand-alone app for the **MPC One G2**, MPC OS 3.11 or later. It is started from its launcher
tile, takes over the screen, pads, Q-Links, audio and MIDI while it runs, and gives the MPC back when you hold MAIN for three seconds.

![screenshot](docs/screenshot.png)

- The K2000's own operating system (v3.87C) on the touch screen: every page, all the DSP algorithms, the effects, the sequencer.
- **Sampling** from the MPC's inputs. One key goes straight there; samples are kept when you quit.
- **199 new sounds** made for it, none from the factory: evolving, rhythmic, noisy, falling apart. 16 drum kits.
- **Tempo.** The K2000 has no tempo-synced modulation, so the app plays the beat to it as controllers (Ctl A to H). Its own
  functions then do synced sample and hold, gates, random pans and bursts. Tap tempo, the song's tempo or MIDI clock: it is all one tempo.
- The MPC's PLAY, STOP and REC run the K2000's sequencer, and the pads play its current track.
- Loads .KRZ, .WAV and .AIF files, and saves to its own disk image.

**You need dumps of your own K2000's ROMs.** None are included or redistributed: see [launcher/ROMs/README.txt](launcher/ROMs/README.txt).

## Install

Download the release zip, copy the `k-2-k` folder into `Launchers/` at the root of an SD card, USB drive or the internal drive, put
your ROMs in its `ROMs/` folder, enable Preferences > Enhancements, and start it from the mode menu. **Save your project first:**
starting it stops the MPC app. [launcher/README.txt](launcher/README.txt) has the controls, [launcher/SOUNDS.txt](launcher/SOUNDS.txt) the sounds.

## Build

`./build.sh` on Linux makes `dist/k-2-k/` and a desk simulator; its first lines say what it needs. The programs and waveforms are
calculated from `factory/`.

## Licence and thanks

GNU AGPL v3: see `LICENSE` and `NOTICE.md`. The engine is [K2000 Reborn](https://github.com/rommix0/kurzweil-k2000-reborn) by rommix0,
without which none of this would exist. Not affiliated with Kurzweil or Young Chang.
