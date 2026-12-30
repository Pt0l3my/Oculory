"""The ping (Oculory 2.6.6): somebody calls you, answers you or whispers to you. Two struck Dwemer glasses, a fifth apart,
the second softer; all of it made here. 16-bit mono WAV, 44.1 kHz.

Usage: python3 tools/ping/make_ping.py OUT.wav   (needs numpy)"""
import sys, wave
import numpy as np

SR = 44100
t = np.arange(int(SR * .95)) / SR


def glass(f, decay):   # a bar's own overtones, the high ones gone first, with a soft knock at the start
    out = sum(g * np.sin(2 * np.pi * f * k * t + p) * np.exp(-t * decay * d) for k, g, d, p in ((1, 1, 1, 0), (2.76, .32, 2.4, .4), (5.4, .11, 4.6, 1.1), (1.003, .35, 1.2, .9)))
    return out * np.minimum(1, t / .004)


def at(x, s, g):
    n = int(s * SR)
    return g * np.concatenate([np.zeros(n), x[:len(x) - n]])


x = at(glass(587.33, 7.5), 0, 1.0) + at(glass(880.0, 6.0), .115, .72)
x *= np.minimum(1, (t[-1] - t) / .06)
x *= .8 / np.abs(x).max()
with wave.open(sys.argv[1], 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
    w.writeframes((x * 32767).astype('<i2').tobytes())
