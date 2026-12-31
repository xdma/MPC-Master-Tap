#!/usr/bin/env python3
"""longcheck.py take.f32 CHANNELS - long Mac capture: USB 1/2 against USB 3/4, and the frame counter on USB 5."""
import sys
import numpy as np
ch = int(sys.argv[2]); a = np.memmap(sys.argv[1], np.float32, "r").reshape(-1, ch)
n = len(a); pair = jumps = silent = 0; first = None; prev = None
for i in range(0, n, 1 << 20):
    b = np.asarray(a[i:i + (1 << 20)]).astype(np.float64)
    pair += int((np.abs(b[:, 0:2] - b[:, 2:4]).max(1) > 1e-9).sum())
    silent += int((np.abs(b[:, 0:2]).max(1) < 1e-7).sum())
    c = np.rint(b[:, 4] * 2**23).astype(np.int64); c = c if prev is None else np.concatenate([[prev], c])
    d = np.flatnonzero((np.diff(c) % 65536) != 1); jumps += len(d)
    if len(d) and first is None: first = (i + int(d[0])) / 44100, int(np.diff(c)[d[0]])
    prev = c[-1]
print(f"{n} frames, {n/44100/60:.2f} min: USB 1/2 vs 3/4 differing frames {pair}, silent frames {silent}, counter breaks {jumps}" + (f", first at {first[0]:.3f} s (step {first[1]})" if first else ""))
