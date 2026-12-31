#!/usr/bin/env python3
"""events.py rec.npy - with a steady tone playing: when each output is silent, and the largest sample-to-sample
step in every 10 ms against the tone's own largest step (a click shows as a ratio well above 1)."""
import sys
import numpy as np
m = np.load(sys.argv[1]).astype(float) / 2**31
for name, c in (("Out 1/2", 0), ("USB 1/2", 6), ("USB 3/4", 8)):
    x = m[:, c:c+2]; on = np.abs(x).max(1) > 1e-6
    w = 441; blocks = np.add.reduceat(on, np.arange(0, len(on), w)) > w // 8
    edges = np.flatnonzero(np.diff(blocks.astype(int))) + 1
    d = np.abs(np.diff(x, axis=0)).max(1); steady = np.median([d[i:i+4410].max() for i in range(0, len(d) - 4410, 4410)] )
    print(f"{name}: starts {'on' if blocks[0] else 'silent'}, changes at {[round(e*w/44100, 2) for e in edges]} s, largest step {d.max()/max(steady,1e-12):.2f} x the tone's (at {d.argmax()/44100:.2f} s)")
