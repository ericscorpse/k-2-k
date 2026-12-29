K_2_K 1.0.0 - a K2000 emulator for the MPC One G2, MPC OS 3.11 or later. By Corpsesoniq. AGPL-3.0, no warranty.

!! SAVE YOUR PROJECT FIRST - starting it stops the MPC app and anything unsaved is lost. !!

INSTALL   Copy the k-2-k folder into Launchers/ on the card. Put dumps of your own K2000's ROMs in its ROMs folder:
          ROMs/README.txt says which. Nothing of the K2000's is included. The first start takes about a minute.
QUIT      Hold MAIN for 3 seconds. Programs, settings and samples in memory are all kept. Don't just switch the MPC off.

TEMPO     One tempo for everything: the synced sounds and the sequencer. Press TAP TEMPO, tap the red BPM at the bottom right
          of the screen. Hold TAP TEMPO and turn the data wheel for exact numbers. The current song keeps it.
          (Tempo on the SONG page works too, but the K2000 forgets that one at STOP if the song was already saved.)
          MIDI clock coming in takes over by itself, and its Start and Stop run the sequencer.
          After a beat of silence the next note starts the bar, so patterns begin under your finger.
          MOD WHEEL (Q-Link 3) is the chaos knob on most of the new sounds.

SONG      The MPC's PLAY, STOP and REC work the K2000's sequencer, and open its SONG page if it is not up. REC arms, PLAY starts.
          PLAY again pauses. STOP when nothing plays: all notes off.
          The pads play the track in RecTrk, with that track's program. To add a part: RecTrk to the next track, pick its
          program, REC, PLAY. After reopening a saved song RecTrk says None until you choose a track.

SAMPLING
  1  Plug into the MPC's inputs and press SAMPLE (red dot, right of the screen). L and R meters should move.
  2  Press Record (first key under the screen). Press SAMPLE again to stop, or it stops by itself after Time (10 s).
  3  Hit the pad that should play it at its original pitch.
  4  Press Yes, then Save.
  5  Press Preview, then OK. It is now a program, numbered from 200.
  Too quiet: raise Gain, or the MPC's record gain knob. Hear the input while recording: Mon On (headphones, or it howls).
  SAMPLE says to press EXIT if you are inside a program editor. From the keymap editor it goes straight in.

CONTROLS  Pads: keys      PAD BANK A-D: octave      Data wheel: Alpha Wheel      DATA -/+: - and +
          Q-Link 1 left/right   Q-Link 2 up/down   Q-Link 3 mod wheel   Q-Link 4 data slider
          Everything else is on the touch screen.

LOAD A KRZ   Put .KRZ files in Disks/ before starting. DISK, Load, pick with the wheel, OK, pick a bank, OK, then
             Append or Fill.
SAVE         DISK, wheel to SCSI 1, Save. That disk is Saves/K2000.img, 16 MB.

SOUNDS    1-40 low machinery   41-75 broken sequences   76-110 things that evolve   111-135 noise with a pulse
          136-160 thrown metal   161-180 whole machines   181-196 drum kits (pad bank A)   197-198 splits
          199 a plain saw with no filter: the K2000 copies it for every new sample, so leave it alone
          The full list is in SOUNDS.txt. Every sound and waveform is ours, made from scratch.

BUILD YOUR OWN   The tempo arrives as controllers, usable as a source anywhere in the program editor:
          Ctl A quarters   Ctl B eighths   Ctl C sixteenths   Ctl D eighth triplets   Ctl F dotted eighths
          Ctl E rises over a bar   Ctl G random bursts   Ctl H last beat of every second bar
          Sample and hold: on the FUN page, Input a = Ctl C, Input b = RandV1, Function = Sample B On A. Then use
          that FUN as the source of a filter, a pan, a pitch, a distortion.

UNINSTALL Delete Launchers/k-2-k. It puts nothing anywhere else (a copy of the program runs from /tmp, which is memory).
LOGS      k-2-k-<date>.log and launcher.log in this folder.
SOURCE    github.com/ericscorpse/k-2-k. The engine is K2000 Reborn by rommix0
          (github.com/rommix0/kurzweil-k2000-reborn). See NOTICE.md.
          Not affiliated with Kurzweil or Young Chang; the name K2000 only says what is emulated.
