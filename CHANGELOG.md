# Changelog

## 0.2.1 (not released yet)

- APPLY also finds the USB bus in projects whose buses have other names: projects made before the Live III, some factory demos,
  renamed buses. It goes by the bus's place in the list of outputs.
- If the bus cannot be told, the screen says "Bus not found. Add it by hand", and nothing is changed.
- After the update the MPC app has to be restarted twice: the new plugin writes its new script at the first start, and the MPC reads
  it at the second. APPLY says "Restart the MPC, then APPLY" if that is what is missing.

## 0.2.0 (2026-12-31)

First public release (prototype).

- One screen on Out 1/2: a dial with OFF and 12 USB pairs, and APPLY. APPLY puts Master Tap on the chosen USB bus by itself,
  through its MPC controller script.
- Without the script the USB copy is put in by hand and set on its own screen: "This copy is on", OUT 1/2 or USB OUT.
- A full USB bus is left as it is, and the pair that plays goes on.
- Checked on an MPC Live III, MPC OS 3.11, with a Mac.
