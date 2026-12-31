#!/usr/bin/env python3
"""compare.py mpc.npy [mac.f32 CHANNELS]
mpc.npy: int32 frames sent by the MPC app (Out 1-6, USB Out 1-8), one clock domain.
mac.f32: float32 frames captured on the Mac (USB inputs from channel 1), recorded at the same time."""
import sys
import numpy as np

def lag_of(ref, x, limit):
    """Frames x is behind ref, by FFT correlation of the first 2^18 frames; |lag| <= limit."""
    n = min(len(ref), len(x), 1 << 18); r, y = ref[:n].astype(float), x[:n].astype(float)
    r -= r.mean(); y -= y.mean()
    c = np.fft.irfft(np.fft.rfft(y, 2 * n) * np.conj(np.fft.rfft(r, 2 * n)), 2 * n)
    k = np.concatenate([np.arange(0, limit + 1), np.arange(-limit, 0)])
    return int(k[np.argmax(c[k])])

def report(name, ref, x, lag):
    a, b = (ref[:len(ref) - lag], x[lag:]) if lag >= 0 else (ref[-lag:], x[:lag])
    n = min(len(a), len(b)); d = (a[:n].astype(np.float64) - b[:n]); rms = np.sqrt((a[:n].astype(np.float64) ** 2).mean()); e = np.sqrt((d ** 2).mean())
    bad = int((np.abs(d) > 0).any(axis=1).sum()); lsb = np.abs(d).max() / 256
    null = "exact, -inf" if e == 0 else f"{20*np.log10(e/rms):.1f} dB"
    g = float((a[:n].astype(np.float64) * b[:n]).sum() / (a[:n].astype(np.float64) ** 2).sum())   # level of the copy
    e2 = np.sqrt(((b[:n] - g * a[:n].astype(np.float64)) ** 2).mean()) / (abs(g) * rms)
    if e: null += f", with gain {20*np.log10(abs(g)):+.3f} dB removed {20*np.log10(max(e2,1e-12)):.1f} dB"
    print(f"{name}: lag {lag} frames ({lag/44.1:.2f} ms), compared {n}, differing {bad}, max diff {lsb:.3f} LSB24, null {null}, level {20*np.log10(max(rms,1e-9)/2**31):.1f} dBFS rms")

m = np.load(sys.argv[1]); out = m[:, 0:2]
for name, c in (("Out 1/2 -> USB 1/2", 6), ("Out 1/2 -> USB 3/4", 8)):
    if np.abs(m[:, c]).max() > 256: report(name, out, m[:, c:c+2], lag_of(out[:, 0], m[:, c], 4096))
    else: print(name + ": USB silent")
if len(sys.argv) > 3:
    ch = int(sys.argv[3]); a = np.fromfile(sys.argv[2], np.float32).reshape(-1, ch).astype(np.float64) * 2**31
    for name, c, k in (("MPC USB 1/2 -> Mac 1/2", 6, 0), ("MPC USB 3/4 -> Mac 3/4", 8, 2)):
        if k + 2 > ch or np.abs(m[:, c]).max() <= 256: continue
        report(name, m[:, c:c+2], a[:, k:k+2], lag_of(m[:, c], a[:, k], min(len(m), len(a)) - 1 if len(m) < 1 << 18 else (1 << 18) - 1))
