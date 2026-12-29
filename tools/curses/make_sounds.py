#!/usr/bin/env python3
"""The curses' sounds (Oculory 2.4.0), all made here: a funeral bell, chains, a chime, a rumble, dogs, a howl, a hen, a sneeze,
a zap. 16-bit mono WAV, 44.1 kHz. Run from the repository: python3 tools/curses/make_sounds.py dist/Sound/FX/Oculory/curses"""
import pathlib, sys, wave
import numpy as np
from scipy.signal import butter, sosfilt
SR = 44100
rng = np.random.default_rng(7)
t_ = lambda s: np.arange(int(SR * s)) / SR
def band(x, lo, hi): return sosfilt(butter(2, [lo, hi], 'bandpass', fs=SR, output='sos'), x)
def low(x, f): return sosfilt(butter(2, f, 'lowpass', fs=SR, output='sos'), x)
def tone(f, amp=1.0): return np.sin(2 * np.pi * np.cumsum(f) / SR) * amp
def fade(x, a=.004, r=.03):
    n, m = int(SR * a), int(SR * r); x = x.copy(); x[:n] *= np.linspace(0, 1, n); x[-m:] *= np.linspace(1, 0, m); return x
def save(name, x, peak=.8):
    x = fade(x); x = x / max(1e-9, np.abs(x).max()) * peak
    with wave.open(str(OUT / (name + '.wav')), 'wb') as w: w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((x * 32767).astype('<i2').tobytes())
def bell():
    t = t_(5.0); f = 196.0
    return sum(a * np.exp(-t * d) * np.sin(2 * np.pi * f * r * t + r) for r, a, d in ((.5, .5, .5), (1, 1, .8), (1.19, .7, 1.1), (1.5, .45, 1.5), (2, .6, 1.7), (2.67, .3, 2.6), (3.01, .25, 3.2), (4.1, .16, 5), (5.4, .1, 7)))
def ring(f, d, n): t = t_(n); return sum(np.exp(-t * d * (1 + k * .4)) * np.sin(2 * np.pi * f * m * t) / (k + 1) for k, m in enumerate((1, 2.76, 5.4, 8.9)))
def chains(seed):
    r = np.random.default_rng(seed); x = np.zeros(int(SR * .55))
    for _ in range(9):
        s = ring(r.uniform(1500, 3400), r.uniform(38, 70), .09) * r.uniform(.3, 1); at = int(r.uniform(0, .42) * SR); x[at:at + len(s)] += s
    return x + band(r.normal(size=len(x)), 2500, 7000) * np.exp(-t_(.55) * 9) * .12
def chime():
    x = np.zeros(int(SR * 2.2))
    for k, f in enumerate((1046.5, 1318.5, 1568.0, 2093.0)):
        s = ring(f, 2.6, 1.7) + ring(f * 1.003, 2.6, 1.7) * .6; at = int(k * .085 * SR); x[at:at + len(s)] += s
    return x
def rumble(): t = t_(1.7); return low(rng.normal(size=len(t)), 90) * np.exp(-((t - .35) / .5) ** 2) * 3 + tone(48 - 10 * t, 1) * np.exp(-t * 2.6) * .4
def voice(f, n, rough=.25, formants=((600, 250, 1), (1200, 400, .6), (2400, 700, .25))):
    ph = np.cumsum(f) / SR; src = 2 * (ph % 1) - 1; src = src + rng.normal(size=len(src)) * rough
    return sum(band(src, max(60, c - w), c + w) * a for c, w, a in formants)
def bark(seed, base):
    r = np.random.default_rng(seed); out = []
    for k in range(r.integers(1, 4)):
        d = r.uniform(.13, .19); t = t_(d); f = base * (1 + .55 * np.exp(-((t - .035) / .03) ** 2)) * r.uniform(.94, 1.06)
        out += [voice(f, len(t), .5) * np.minimum(1, t / .008) * np.exp(-((t - .04) / .07) ** 2 * (t > .04)), np.zeros(int(SR * r.uniform(.09, .24)))]
    return np.concatenate(out)
def howl(): t = t_(2.6); f = 330 + 190 * np.minimum(1, t / .55) - 120 * np.clip((t - 1.5) / 1.1, 0, 1) + 7 * np.sin(2 * np.pi * 5.2 * t); return voice(f, len(t), .06, ((520, 200, 1), (950, 260, .5), (1900, 500, .12))) * np.minimum(1, t / .25) * np.clip((2.6 - t) / .8, 0, 1)
def hen(seed, end):
    r = np.random.default_rng(seed); out = []
    for k in range(r.integers(2, 5)):
        d = r.uniform(.07, .11); t = t_(d); out += [voice(np.full(len(t), r.uniform(330, 400)) * (1 + 1.2 * t), len(t), .35, ((900, 300, 1), (1900, 500, .8), (3200, 600, .3))) * np.sin(np.pi * t / d), np.zeros(int(SR * r.uniform(.07, .16)))]
    if end: d = .34; t = t_(d); out += [voice(430 + 420 * np.sin(np.pi * t / d), len(t), .3, ((1100, 350, 1), (2300, 600, .8), (3500, 700, .3))) * np.sin(np.pi * t / d) ** .6 * 1.6]
    return np.concatenate(out)
def sneeze():
    a = t_(.42); b = t_(.36); inh = band(rng.normal(size=len(a)), 900, 3200) * (a / .42) ** 2 * .35
    return np.concatenate([inh, np.zeros(int(.05 * SR)), band(rng.normal(size=len(b)), 1400, 7000) * np.exp(-b * 11) + voice(260 - 260 * b, len(b), .4) * np.exp(-b * 9) * .9])
def zap(): t = t_(.35); return band(rng.normal(size=len(t)) * (rng.random(len(t)) > .55), 900, 8000) * np.exp(-t * 13) + tone(2400 * np.exp(-t * 14) + 110, .5) * np.exp(-t * 10)
OUT = pathlib.Path(sys.argv[1]); OUT.mkdir(parents=True, exist_ok=True)
save('bell', bell(), .75); save('chime', chime(), .6); save('rumble', rumble(), .9); save('howl', howl(), .7); save('sneeze', sneeze(), .75); save('zap', zap(), .6)
for k in range(1, 5): save(f'chain_{k}', chains(k), .55)
for k, b in ((1, 210), (2, 260), (3, 170)): save(f'bark_{k}', bark(k, b), .8)
for k in (1, 2, 3): save(f'hen_{k}', hen(k, k == 3), .6)
print(len(list(OUT.glob('*.wav'))), 'sounds')
