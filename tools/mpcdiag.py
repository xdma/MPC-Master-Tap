#!/usr/bin/env python3
"""Reads Master Tap's counters and the test-only PCM observer from the MPC over SSH.

mpcdiag.py IP stat                    instances: role, block, latency, underruns, CPU
mpcdiag.py IP order                   how the tap and the outputs are scheduled inside one engine cycle
mpcdiag.py IP pcm                     observer header (online comparison result)
mpcdiag.py IP compare LAG             start the online comparison: Out 1/2 delayed by LAG against USB 1/2 and 3/4
mpcdiag.py IP rec SECONDS OUT.npy     exact samples sent to the outputs: Out 1-6, USB Out 1-8 (int32)
"""
import struct, subprocess, sys, time
import numpy as np

IP, CMD = sys.argv[1], sys.argv[2]
SSH = ["ssh", "-o", "ConnectTimeout=5", "-o", "StrictHostKeyChecking=no", "-o", "UserKnownHostsFile=/dev/null",
       "-o", "LogLevel=ERROR", "-o", "BatchMode=yes", "root@" + IP]
ROLE, STATE = ["off", "TAP", "USB OUT"], ["waiting", "PLAYING", "LOOP"]
HEAD = 136  # sizeof(Head) in tests/device/pcmtap.c

def sh(cmd, data=None):
    return subprocess.run(SSH + [cmd], input=data, stdout=subprocess.PIPE, check=True).stdout

def control(arm=None, compare=None, lag=None):
    """Rewrites the first 32 bytes of the header in place. `1<>` opens without truncating: truncating a
    mapped file would crash the MPC app."""
    v = list(struct.unpack("<7Ii", sh("dd if=/dev/shm/pcmtap bs=32 count=1 2>/dev/null")))
    assert v[0] == 0x50434D54, "observer not loaded"
    if arm is not None: v[4] = arm
    if arm == 1: v[5] = 0
    if compare is not None: v[6] = compare
    if lag is not None: v[7] = lag
    sh("cat 1<>/dev/shm/pcmtap", struct.pack("<7Ii", *v))

def diag():
    b = sh("cat /dev/shm/mastertap")
    slots = []
    for i in range(16):
        v = struct.unpack_from("<Q2I5Q6IQ", b, 16 + 128 * i)
        slots.append(dict(zip("id role frames calls played silent busy max under resync locks state latency rate refused".split(), v)))
    ev = np.frombuffer(b, np.dtype([("ns", "<u8"), ("thread", "<u4"), ("slot", "<u2"), ("frames", "<u2"), ("written", "<u8"), ("end", "<u8")]), 8192, 16 + 128 * 16)
    return slots, ev

def pcm():
    v = struct.unpack("<4I3Ii3Q2Q2Q2Q2I3Q", sh(f"dd if=/dev/shm/pcmtap bs={HEAD} count=1 2>/dev/null")[:struct.calcsize("<4I3Ii3Q2Q2Q2Q2I3Q")])
    k = "magic keep capacity channels arm frames compare lag calls total compared mis12 mis34 first12 first34 last12 last34 max12 max34 short errors nonzero".split()
    return dict(zip(k, v))

if CMD == "stat":
    for i, s in enumerate(diag()[0]):
        if not s["id"]: continue
        us = s["busy"] / max(1, s["calls"]) / 1000
        load = s["busy"] / max(1, s["calls"]) / (1e9 * max(1, s["frames"]) / max(1, s["rate"])) * 100
        print(f"slot {i} {ROLE[s['role']]:8} block {s['frames']} rate {s['rate']} calls {s['calls']} avg {us:.2f} us ({load:.3f}% of a core) max {s['max']/1000:.1f} us", end="")
        if s["role"] == 2: print(f" | {STATE[s['state']]} latency {s['latency']} underruns {s['under']} resyncs {s['resync']} locks {s['locks']} played {s['played']} silent {s['silent']}", end="")
        if s["role"] == 1: print(f" | refused {s['refused']}", end="")
        print()
elif CMD == "order":
    slots, ev = diag(); ev = np.sort(ev[ev["ns"] > 0], order="ns")
    tap = [i for i, s in enumerate(slots) if s["id"] and s["role"] == 1][0]
    t = ev[ev["slot"] == tap]
    print(f"tap: {len(t)} calls, threads {len(set(t['thread']))}, blocks {sorted(set(t['frames'].tolist()))}, period median {np.median(np.diff(t['ns']))/1e6:.4f} ms")
    for i, s in enumerate(slots):
        if not s["id"] or s["role"] != 2: continue
        o = ev[ev["slot"] == i]; j = np.searchsorted(t["ns"], o["ns"]); j = np.clip(j, 1, len(t) - 1)
        d = np.where(np.abs(o["ns"].astype(np.int64) - t["ns"][j].astype(np.int64)) < np.abs(o["ns"].astype(np.int64) - t["ns"][j-1].astype(np.int64)), o["ns"].astype(np.int64) - t["ns"][j].astype(np.int64), o["ns"].astype(np.int64) - t["ns"][j-1].astype(np.int64))
        same = np.isin(o["thread"], list(set(t["thread"])))
        print(f"out slot {i}: {len(o)} calls, threads {len(set(o['thread']))}, tap first {np.mean(d>0)*100:.1f}%, offset min {d.min()/1000:.1f} median {np.median(d)/1000:.1f} max {d.max()/1000:.1f} us")
elif CMD == "pcm":
    p = pcm(); print("\n".join(f"{k} {v}" for k, v in p.items()))
elif CMD == "compare":
    control(compare=1, lag=int(sys.argv[3]))
elif CMD == "rec":
    n = int(float(sys.argv[3]) * 44100); control(arm=1)
    time.sleep(float(sys.argv[3]) + 0.5); control(arm=0)
    need = HEAD + n * 14 * 4
    raw = sh(f"dd if=/dev/shm/pcmtap bs=65536 count={need // 65536 + 1} 2>/dev/null")[HEAD:need]
    a = np.frombuffer(raw, "<i4").reshape(-1, 14); np.save(sys.argv[4], a)
    print("frames", len(a), "peak dBFS per channel", [f"{20*np.log10(max(1,abs(c.astype(np.int64)).max())/2**31):.1f}" for c in a.T])
