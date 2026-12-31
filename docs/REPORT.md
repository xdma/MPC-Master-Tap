# Master Tap: engineering report

## 0.2.1: projects with other bus names (2026-12-31)

0.2.0 looked for the bus by its name, "USB Out 3/4", and failed where the buses are called something else: 16 buses "Outputs 1/2" to
"Outputs 31/32" in the factory demo Electronic Horizon. Now the script takes the usual name if there is one, else the bus's
place: the outputs come in a fixed order, three analog pairs and then the USB pairs.

On the Live III, MPC OS 3.11, all 24 USB channels recorded on the Mac while the demo's song played:

| Check | Result |
|---|---|
| Electronic Horizon, a copy on each of the 12 USB places (racks loaded by a script), one pair switched on at a time | each time only the expected pair carries signal |
| Electronic Horizon, APPLY pressed on the screen: USB 3/4 and 23/24 | the copy is added, only that pair carries signal |
| Electronic Horizon, "Outputs 13/14" renamed to "To Cubase", APPLY for USB 7/8 | only USB 7/8 carries signal |
| New project, usual names, APPLY for USB 3/4; "USB Out 7/8" renamed, APPLY for USB 7/8 | added to the right bus, state ON (the project is empty: no recording) |
| Update from 0.2.0: APPLY in the demo after the first restart, then after the second | refused, nothing changed; then works |

"Bus not found. Add it by hand" was seen in host tests only: the MPC does not allow two buses with one name. The texts on the
screen were not looked at in this round; the plugin's state was read from the saved racks. `scriptVersion` in the script's
ini is the version of the MPC's scripting interface: with 1.1 the MPC skips the script without a word, so a test holds it at 1.0.

## 0.2.0: APPLY (2026-12-31)

The sections below describe 0.1.0; the audio link (`src/link.h`) is unchanged. New: one screen on Out 1/2 with one dial
(OFF or 12 USB pairs) and APPLY, which puts the output on the USB bus.

How: a plugin cannot add an effect, but the MPC's controller scripts can load an FX rack onto the current track. The
plugin opens the ALSA port "Master Tap Link" and installs a script that binds to it. APPLY: the script saves the bus's
rack to `/run/mastertap/in.xfx`, the plugin adds itself (`src/rack.h`), the script loads the result with the bus as current
track, then makes the earlier track current again. Loading a rack replaces the chain, hence the round trip.

Measured on the Live III, MPC OS 3.11, 128 frames, 44.1 kHz, with a build in which a press saved in a rack counts
(`MASTERTAP_TEST_PRESS`), except where the screen is named:

| Check | Result |
|---|---|
| APPLY for USB 3/4 with AIR Delay in slot 2 | AIR Delay stays in slot 2, Master Tap in slot 3, state ON, earlier track current again |
| APPLY for USB 1/2 with four effects | BUS FULL, the four effects untouched |
| APPLY for USB 23/24 | added, ON |
| Frame counter on Out 1/2, recorded on the Mac, USB 23/24 then 1/2 | 882000 frames each, 0 breaks, only that pair carries signal |
| On the screen, normal build: one tap on the dial, data wheel two clicks | USB 3/4, APPLY turns amber; a double tap opens the MPC's large knob |
| On the screen, normal build: APPLY | on USB 3/4, "The master is on USB 3/4", the page stays open |
| On the screen, normal build: 23/24, then OFF, then 3/4, each with APPLY | each takes effect, texts and lamp follow |
| Frame counter on USB 5/6 while APPLY adds Master Tap to USB 23/24 | 529200 frames recorded on the Mac, **0 breaks**: the engine keeps running on a bus that APPLY does not touch |
| The target pair itself, master silent, while APPLY adds Master Tap to it | only 64 samples of 1 to 3 steps of 32 bits (-177 dBFS or less), no click. (An earlier "signal on USB 24" was this, misread by the check script) |
| On the screen: a full bus | "No free insert slot on the bus", amber "!"; the pair that played goes on (fixed after it was found to stop; host test added) |
| On the screen: the copy on the USB bus; a drag on the dial | pair ("Set it to the pair of this USB bus"), "Playing the master"; the drag turns the dial |
| Save, restart the MPC app, open the project | USB 3/4 comes on by itself, no APPLY needed |
| Host tests, plain, ASan/UBSan, TSan | pass |

### By hand, without the script

Done twice on the release build: with the script's folder moved away, and with **Unverified Controller Scripts switched off**
in Preferences (then switched on again). The screens were the same both times (`docs/img/screen-mpc.png`):

| Step | What the screen says |
|---|---|
| second Master Tap put on USB Out 3/4 by hand, opened | "This copy is on" OUT 1/2, "Two masters: set one to USB OUT" |
| USB OUT pressed, dial to USB 3/4 | "Set it to the pair of this USB bus", "Off. Choose it on Out 1/2" |
| Out 1/2: USB 5/6, a bus without a copy, APPLY | "!", "No script. Add USB copy by hand" |
| Out 1/2: dial to USB 3/4 | "Press APPLY to switch it on" |
| APPLY | "The master is on USB 3/4"; the copy says "Playing the master" |

| Recording on the Mac, frame counter on Out 1/2, APPLY pressed at 3 s | Result |
|---|---|
| no script, copy put on USB 3/4 by hand | only USB 3/4 carries signal; 64 samples of fade-in, then 295357 frames, 0 breaks |
| Unverified Controller Scripts off, copy put on USB 3/4 by hand | only USB 3/4 carries signal; 64 samples of fade-in, then 298074 frames, 0 breaks |
| with the script, no copy on USB 5/6 | the script adds it; only USB 5/6 carries signal, 64 samples of fade-in, then 0 breaks |

First start on an MPC without the script: APPLY says "Restart the MPC, then APPLY"; a copy added by hand after that works at once.
OUT 1/2 pressed on the copy: "Two masters: set one to USB OUT"; USB OUT again: its pair is kept, "Playing the master".
With the switch on again, APPLY for USB 3/4 with AIR Delay Pro in slot 1: it stays there, Master Tap goes to slot 2 (read from
the rack files and the MPC's log; no screen or recording).

A song: the author recorded a real track over USB into Cubase with 0.1.0 and found it good.

Not verified in 0.2.0: the first Q-Link on hardware (injected turns do not reach stock effects either, so the test says
nothing), a press while the sequencer plays a song, the settings of other effects on the bus after APPLY,
saving and opening a project with a copy added by hand (host test only), models without 12 USB pairs. The full bus was tried
on the MPC before the manual setup was added, not after. The first Q-Link does not turn the dial of the copy on a USB bus.

Device: Akai MPC Live III, MPC OS 3.11, 44.1 kHz, block 128. Mac: native USB audio device "MPC LIVE III",
24 in / 24 out. Date: 2026-12-31. Test signals: own sine, noise and frame counter at modest level.

## Answer

It works: the stereo master, after track effects, sends, returns and the Out 1/2 inserts, was on the analog
outputs and on USB 1/2 and USB 3/4 at the same time, and the USB samples were **bit-identical** to the samples
the MPC sent to Out 1/2, one block (128 frames, 2.90 ms) later. This holds with the Out 1/2 fader at 0 dB,
because the tap sits **before** that fader.

## Is there a simpler native path?

None found.

- An MPC output bus has 4 inserts, no sends and no routing. A track's output is one destination.
- Preferences > Audio Device has only 32 I/O and the USB channel count (8/24).
- With noise on Out 1/2, all 24 USB channels on the Mac were silent (peak 4.7e-10).
- Not inspected: output choices of returns and submixes; the lower part of Preferences > Audio/Export.

What made a small solution possible: inserts on a **USB Out bus** are processed even when nothing is routed to
it. The receiver is therefore an effect on that bus. No instrument track is needed.

## Design

- One VST2 effect, Mode OFF / TAP / USB OUT. MPC loads all instances into one process, so the link is a static
  ring of 32768 stereo frames. No lock, allocation, system call or wait in the audio path.
- MPC runs its audio graph on 4 real-time threads. The tap ran before the two outputs in 15.7 % and 92.4 % of
  cycles, so the reader always takes the previous cycle's block: constant latency whatever the order.
- Tap missing or late: 64-frame fade to silence, then lock again (16 calls, about 46 ms at block 128).

## Measurements

| Check | Result |
|---|---|
| Out 1/2 vs USB 1/2 and USB 3/4, samples passed to the audio driver, noise, 5 s | 220372 frames, **0 differ**, lag 128 |
| Same with AIR Delay + AIR Compressor on the master, Reverb Pro and Delay Pro on returns | 43972 frames, **0 differ** |
| Same, Out 1/2 fader at +2.887 dB | null -150.7 dB after gain correction (pre-fader tap confirmed) |
| Mac USB capture vs the samples on the MPC side | max difference 0.004 of a 24-bit step, null about -152 dB (float32 rounding), no gaps |
| Analog Out 1/2 recorded through a Universal Audio interface together with USB | correlation median 0.912, minimum 0.845; residual limited by noise. Proves presence, not a precise null |
| Out 1/2 mute | analog silent, USB keeps playing |
| TAP bypassed and re-enabled | analog uninterrupted; USB silent, then back at latency 128, no click |
| USB OUT bypassed and re-enabled | that pair silent, then back at latency 128; no click (largest step 1.04x the tone's own); the other pair and analog untouched |
| Impulses every 22050 frames through the master effects | USB onsets exactly 128 frames after Out 1/2 on both pairs; 12 onsets on the Mac, all exactly 22050 apart |
| Instance deleted during playback | no disturbance |
| USB OUT placed before TAP on one bus | detected, `LOOP!`, no runaway; one ~46 ms gap with a click on the master |
| CPU, one core | TAP 0.024 %, each USB OUT up to 0.06 %; longest single call: see stress |
| RAM | library with ring 0.5 MB mapped once, shared by all instances (332 KB file-backed resident in the diagnostic build) |
| Host tests | blocks 32 to 512 bit-identical; ASan, UBSan, TSan clean; SDK host_sim 20 passed; validator 0 errors, 1 warning (no Knob FX knobs) |

### Stress, 31 minutes

Noise on the master with AIR Delay, AIR Compressor, two return effects, one TAP and two USB OUT. Around minutes
7 to 9 PLAY was pressed and the MPC was switched between its menu, main and mixer screens by injected button presses.

| Check | Result |
|---|---|
| MPC side, every frame: Out 1/2 delayed by 128 vs USB 1/2 and USB 3/4 | 82329472 frames, **0 differ** |
| Mac side, 31.00 min, 82026000 frames: USB 1/2 vs USB 3/4 | **0 differ**, 0 silent frames, 0 time gaps, 0 overloads |
| Mac side, frame counter on USB 5 | **0 breaks**: no frame lost or repeated between the MPC engine and the Mac |
| Underruns, resyncs during the run | 0, 0; latency stayed 128, so no drift |
| Longest single call | TAP 89.3 us, USB OUT 33.0 us, of a 2902 us block |
| MPC process memory (VmRSS) and threads before / after | 464232 kB / 464232 kB, 50 / 50 |

The Mac capture held the USB channels only, so "Out 1/2 equals USB" for the whole run rests on the MPC-side comparison;
the Mac side proves that the USB stream arrived unbroken.

### Release build on the MPC

Built without `MASTERTAP_DIAG`; the installed library's MD5 matched the local file (`635f7c1dd4060e119bbc43a4a5b0efc1`).

| Check | Result |
|---|---|
| Out 1/2 vs USB 1/2 and 3/4, noise through the same effects, 5 s | 220372 frames, **0 differ**, lag 128 |
| Same comparison running online for about 4.7 min | 12601472 frames, **0 differ** |
| Mac capture vs MPC USB samples | null -152.4 dB (float32 rounding), no gaps |

The 31-minute stress, the CPU figures, bypass, impulse and loop tests were done with the diagnostic build. The release
build differs only by the counters.

### Projects

| Check | Result |
|---|---|
| Save, New Project, load the saved project | Mode of all three instances restored, outputs locked by themselves, 0 underruns, 0 frames differ |
| All instances deleted in a running MPC app, then TAP and one USB OUT added again (release build) | library gone from the process map, same process alive; after re-adding 220372 frames, **0 differ**, lag 128 |
| New Project | MPC OS 3.11 exits (code 0, no crash report) and starts again. **The same happens in an empty project without Master Tap**, so Master Tap is not the cause. Both runs had the test shims preloaded; not repeated without them |

## Leakage and memory

Unused outputs stayed at the driver's floor (Out 3-6 and USB 7/8 at -186.6 dBFS) while the master played. MPC process memory
was the same before and after 31 minutes.

## Not verified

- Block sizes other than 128 on the device (host tests only); sample rates other than 44.1 kHz.
- A real song was not measured; the author recorded one into Cubase and found it good. The signals here were synthetic.
- The physical volume knob.
- A 30-minute run of the release build.
- Other MPC models, and the 32-bit build on hardware.
- Loop detection with an effect between USB OUT and TAP: known not to work.

## Licences

SDK: MIT. Recorder (GPL-3.0), Spectral Sidechain (MIT) and Stream (MIT) were studied; no code was copied.
`dso_fini.cpp` follows the idea used in the author's DT Track.
