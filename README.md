# Master Tap

**Master Tap** is a free, open-source effect for the **Akai MPC Live III** that sends the finished stereo master (after track
effects, sends, returns and master inserts) to any of the MPC's USB output pairs, at the same time as the analog
Out 1/2. Record the whole mix in your DAW over the one USB cable: no extra audio driver, no helper app, no track rerouting.

![Master Tap on the MPC: the copy on USB Out 3/4, and the one on Out 1/2 after APPLY](docs/img/screen-mpc.png)

- **One dial and APPLY.** Choose one of 12 USB pairs on Out 1/2 and press APPLY. Master Tap puts itself on that USB bus.
- **Bit-identical.** The USB samples equal the ones the MPC sends to Out 1/2 with its fader at 0 dB, one audio block later.
- **Small.** Well under 0.1 % of one CPU core per instance.
- **Works without scripts too.** If you keep Unverified Controller Scripts off, you put the second copy in
  [by hand](#use-without-the-controller-script).

Status: **prototype**. It works on the author's MPC Live III, but it is young: expect rough edges.
[Download](../../releases) · [Install](#install) · [What was measured](docs/REPORT.md)

> **Known problem in 0.2.0: older projects.** APPLY says "Not added. Try APPLY again" when the project's USB buses are not named
> "USB Out 1/2", "USB Out 3/4" and so on. This happens in projects made before the Live III, in some factory demos, and after a bus is
> renamed. Projects made on the Live III are fine. A fix that supports older projects is coming soon. Until then, try
> adding the USB copy [by hand](#use-without-the-controller-script): that does not use the bus names.

## Requirements

- Akai MPC Live III, standalone mode. Tested on MPC OS 3.11 only; plugins need 3.10.1 or later.
- A computer that sees the MPC's USB audio. Tested on a Mac.

Other MPC models are not tested. Please tell me how it goes in [Issues](../../issues).

## Install

Get the plugin folder `Shostak - VST - Master Tap` from the zip on the [Releases](../../releases) page, or
[build it yourself](#build-from-source). It goes into **`VST2 Plugins`** at the root of the MPC's **internal drive**. Keep the
folder name exactly as it is:

```
<internal drive>/VST2 Plugins/Shostak - VST - Master Tap/plugin.json
<internal drive>/VST2 Plugins/Shostak - VST - Master Tap/VST/...
```

**By hand.** Copy the folder there with any route you have to the internal drive. This is the standard install for MPC plugins;
the author has only installed Master Tap over the network.

**Over the network (tested).** With the MPC in developer mode (which starts its SSH server) and on the same network as
your computer, the SDK's `mpc_remote.py` (in this repository's `deps/mpc-plugin-sdk` submodule) copies it for you:

```bash
python3 deps/mpc-plugin-sdk/tools/mpc_remote.py <mpc-ip> add master-tap-0.2.0-mpc.zip --drive 1
```

`--drive 1` is the internal drive; `mpc_remote.py <mpc-ip> info` shows the list.

Then, on the MPC:

1. Save your project: the next steps restart the MPC app.
2. **Preferences > Enhancements (Beta)**: switch on **Enable Enhancements** and **External Plugin Support**. Also switch on
   **Unverified Controller Scripts** if APPLY should add the USB copy by itself (the script is not signed by Akai).
3. Restart the MPC app: it looks for plugins only when it starts.
4. Put Master Tap on Out 1/2 once. It writes its script to `MPC Documents/Devices/Master Tap/` on the internal drive. The
   MPC reads scripts only when it starts, so **restart the app once more** before the first APPLY.

No system file is changed. To uninstall, delete `Shostak - VST - Master Tap` from `VST2 Plugins` and the folder
`MPC Documents/Devices/Master Tap`, then restart the MPC app. Projects that use it lose the effect.

## Use

1. Mixer > EFFECTS > outputs. On **Out 1/2** put Master Tap in the **last** used insert slot and open it.
2. Turn the dial to a USB pair, 1/2 to 23/24: drag it, use the data wheel, or double-tap it for the MPC's large knob.
   Nothing changes yet.
3. Press **APPLY**. Master Tap puts itself on that USB Out bus, after the effects that are there, and starts.
4. In your DAW, record that pair of the MPC's USB inputs ("MPC LIVE III" on a Mac).

APPLY is amber when it has something to do. Choose OFF and press it to stop. A copy it added earlier stays on its bus and
passes the bus's own audio while it is off.

| The screen says | What to do |
| --- | --- |
| No free insert slot on the bus | Free a slot on that USB bus or choose another pair. Nothing was changed; the pair that plays goes on |
| Restart the MPC, then APPLY | The MPC has not loaded the script yet: restart the MPC app |
| No script. Add USB copy by hand | The script does not answer: use the steps below, or switch Unverified Controller Scripts on and restart |
| Bus not found. Add it by hand | The project has no output at the place of that USB pair, or two with one name: use the steps below |
| Two masters: set one to USB OUT | Two copies are set to OUT 1/2: set the one on the USB bus to USB OUT |

## Use without the controller script

For an MPC with Preferences > Enhancements > **Unverified Controller Scripts** off. You put both copies in yourself.
Example for USB 3/4:

1. Mixer > EFFECTS > outputs. On **Out 1/2** tap the first empty insert slot after your effects, then
   **External Plugins** > **Master Tap** > **SELECT**.
2. Do the same on **USB Out 3/4**, then tap the filled slot to open this second copy. It says
   "Two masters: set one to USB OUT".
3. On this second copy, bottom left under "This copy is on", press **USB OUT**. The screen says "Set it to the pair of this
   USB bus": turn the dial to **USB 3/4** by a drag or the data wheel (the Q-Link does not turn this one).
   It says "Off. Choose it on Out 1/2".
4. Open the Master Tap on **Out 1/2**. Leave it on **OUT 1/2**, turn the dial to **USB 3/4**: "Press APPLY to switch it on".
5. Press **APPLY**. It says "The master is on USB 3/4", and the copy on the USB bus says "Playing the master".

For another pair, put one more copy on that USB bus in the same way. From then on the dial and APPLY on Out 1/2 switch between
the pairs that have a copy. The plugin cannot see which bus it is on: if the copy is set to another pair than its bus,
the master comes out of the bus it sits on, not the pair on the dial.

## Know before you use it

- The tap sits before the Out 1/2 **fader and mute**. They change the speakers only; USB keeps its level.
- USB is one audio block behind the analog output (128 frames, 2.9 ms at 44.1 kHz).
- While it is on, Master Tap **replaces** what is on the USB bus. Anything else routed there is not heard.
- APPLY loads the USB bus's effect chain again with Master Tap added: the other effects on that bus restart.
- One Master Tap per project controls USB. A second one set to OUT 1/2 passes audio and says so.
- Do not send the USB pair back into the MPC's own USB input from the DAW: that is an ordinary feedback loop.

Not tried yet: APPLY while a song plays, a project saved and opened with a copy added by hand, other MPC models. The full
list is in the [report](docs/REPORT.md).

## Build from source

macOS or Linux with Python 3.9+; the SDK's build tool explains what toolchain it needs.

```bash
git clone --recurse-submodules https://github.com/xdma/MPC-Master-Tap
```

```bash
python3 deps/mpc-plugin-sdk/tools/build.py plugins/MasterTap
```

```bash
tools/check_undefined.sh
```

```bash
sh tests/host/run.sh
```

The plugin folder lands in `plugins/MasterTap/build/`. `check_undefined.sh` finds undefined symbols, which would stop the MPC
from loading the plugin. `run.sh` runs the host tests, plain and with sanitizers. `tools/make_skin.py` (needs Pillow and
one build) draws the screen again.

## How it works

The MPC loads all plugin instances into one process. The copy on Out 1/2 writes the master into a lock-free ring, and the copy on
the USB bus plays it one block later. A plugin cannot add an effect to another bus, so for APPLY Master Tap talks to
a small controller script: the script saves the USB bus's effect rack, the plugin adds itself to it, the script loads it
back. Design and measurements: [docs/REPORT.md](docs/REPORT.md).

## Repository

- `plugins/MasterTap/`: the plugin (MPC Plugin SDK project) and its [brand notes](plugins/MasterTap/brand/BRAND.md).
- `deps/mpc-plugin-sdk/`: the official [Akai MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk), a submodule.
- `tests/host/`: tests that run on the computer. `tools/`: skin generator, checks, measurement scripts.
- Development tools, not needed for use:

| Path | What |
|---|---|
| `tests/device/TapTestSignal` | effect that makes a sine, noise, impulses or a frame counter |
| `tests/device/luaprobe/` | test-only script and port that run a Lua file inside the MPC app |
| `tests/device/pcmtap.c` | test-only LD_PRELOAD observer of the MPC's `snd_pcm_writei`; lives in `/run`, gone after a reboot |
| `tools/usbrec.c` | bit-exact Core Audio recorder that reports gaps |
| `tools/mpcdiag.py`, `compare.py`, `longcheck.py`, `events.py`, `analog.py` | reading and comparing captures |

## Credits

- The [Akai MPC Plugin SDK](https://github.com/inmusic-software/mpc-plugin-builder-sdk) by inMusic.
- Titillium Web font (SIL Open Font License) for the text baked into the skin.

By the same author: [DT Track](https://github.com/xdma/DigitaktBridge), Elektron Digitakt tracks over USB on the MPC.
Videos: [youtube.com/@DimaShostak](https://www.youtube.com/@DimaShostak).

Master Tap is an independent project, not made or endorsed by Akai. Akai Professional and MPC are trademarks of inMusic Brands.
VST is a trademark of Steinberg Media Technologies.

## Licence

GPL-3.0-or-later, see [LICENSE](LICENSE). The SDK is MIT. The SHOSTAK name and mark (`plugins/MasterTap/brand/source/`)
identify the author; the licence gives no trademark rights to them.
