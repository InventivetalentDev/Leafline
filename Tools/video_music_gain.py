#!/usr/bin/env python3
"""The level of the game's music in a recording: fits Art/Audio/<track>.wav to a recording made with the music on
(least squares after finding the lag) and prints the gain in dB to give the file so it sits as in the game."""
import sys, wave
import numpy as np

def load(path):
    w = wave.open(path); n = w.getnframes()
    x = np.frombuffer(w.readframes(n), dtype='<i2').astype(np.float64) / 32768.0
    x = x.reshape(-1, w.getnchannels())
    assert w.getframerate() == 48000
    return x

rec, mus = load(sys.argv[1]), load(sys.argv[2])
skip = float(sys.argv[3]) if len(sys.argv) > 3 else 0.0
rec = rec[int(skip * 48000):]
r, m = rec.mean(axis=1), mus.mean(axis=1)
n = 1 << int(np.ceil(np.log2(len(r) + len(m))))
xc = np.fft.irfft(np.fft.rfft(m, n) * np.conj(np.fft.rfft(r, n)), n)   # lag of the recording within the music
lag = int(np.argmax(xc)); lag = lag if lag < len(m) else lag - n
seg = mus[lag:lag + len(rec)] if lag >= 0 else None
if seg is None or len(seg) < len(rec):
    idx = (np.arange(len(rec)) + lag) % len(mus); seg = mus[idx]          # the loop wraps
g = [float(np.dot(rec[:, c], seg[:, c]) / np.dot(seg[:, c], seg[:, c])) for c in range(2)]
corr = float(np.dot(r, seg.mean(axis=1)) / np.sqrt(np.dot(r, r) * np.dot(seg.mean(axis=1), seg.mean(axis=1))))
gm = float(np.dot(r, seg.mean(axis=1)) / np.dot(seg.mean(axis=1), seg.mean(axis=1)))
rms = lambda x: 20 * np.log10(np.sqrt(np.mean(x ** 2)) + 1e-12)
print(f"lag {lag / 48000:.3f} s into the track, correlation {corr:.3f}")
print(f"gain L {20 * np.log10(abs(g[0])):.2f} dB, R {20 * np.log10(abs(g[1])):.2f} dB, mono {20 * np.log10(abs(gm)):.2f} dB (sign {np.sign(gm):+.0f})")
print(f"recording {rms(r):.1f} dBFS rms; music part {rms(gm * seg.mean(axis=1)):.1f} dBFS; rest (wind) {rms(r - gm * seg.mean(axis=1)):.1f} dBFS")
