#!/usr/bin/env python3
"""analog.py usb.f32 interface.f32  - same moment: USB 1/2 on the Mac against the analog Out 1/2 through an audio
interface (48 kHz, inputs 1/2). Short windows, because the two devices run on different clocks."""
import sys
import numpy as np
u = np.fromfile(sys.argv[1], np.float32).reshape(-1, 4)[:, :2].astype(float)
a = np.fromfile(sys.argv[2], np.float32).reshape(-1, 2).astype(float)
n = 4410; m = 4800; N = 1 << 19
A = np.fft.rfft(a - a.mean(0), N, axis=0); lags, cor, gain = [], [], []
for s in range(22050, len(u) - 44100, 22050):
    w = np.fft.irfft(np.fft.rfft(u[s:s+n], axis=0), m, axis=0) * m / n
    q = np.fft.irfft(A * np.conj(np.fft.rfft(w, N, axis=0)), N, axis=0).sum(1)[:len(a) - m]
    i = int(np.argmax(q)); x = a[i:i+m]
    cor.append((x * w).sum() / (np.linalg.norm(x) * np.linalg.norm(w))); gain.append(20*np.log10(np.linalg.norm(x) / np.linalg.norm(w))); lags.append(i / 48000 - s / 44100)
print(f"{len(cor)} windows of 100 ms: correlation min {min(cor):.3f} median {np.median(cor):.3f}; analog level {np.median(gain):+.1f} dB re USB; delay change over the take {1e6*(lags[-1]-lags[0]):.0f} us")
