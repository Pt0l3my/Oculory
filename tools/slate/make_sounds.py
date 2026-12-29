"""The device's sounds (Oculory 2.1.7): typing, the scroll tap, the camera and "sent", four choices each, and
single keys of each typing (key_<choice>_1 to 6, one for each key a finger hits; 2.1.8). 16-bit mono
WAV, 44.1 kHz, written to Sound/FX/Oculory/device/<what>_<choice>.wav.

Made from the Android Open Source Project's interface sounds (frameworks/base/data/sounds/effects, Apache License 2.0:
dist/SKSE/Plugins/Oculory/Licenses/AOSP-sounds.txt), levelled, some of them lowered, dulled or laid out as typing. The
bubbles are a tone of our own that glides up, over Android's key press.

Usage: python3 make_sounds.py AOSP_EFFECTS_FOLDER OUT_FOLDER   (needs ffmpeg, numpy, scipy)"""
import os, subprocess, sys, wave
import numpy as np
from scipy.signal import butter, sosfilt, sosfiltfilt

SRC, OUT = sys.argv[1], sys.argv[2]
SR = 44100
# how much louder than the levels below the files are written (the plugin plays them at 35 to 65%)
GAIN = {'key': 2.3, 'tap': 2.3, 'typing': 2.7, 'camera': 1.44, 'sent': 3.3}


def load(name):
    r = subprocess.run(['ffmpeg', '-v', 'error', '-i', os.path.join(SRC, name), '-ac', '1', '-ar', str(SR), '-f', 'f32le', '-'], capture_output=True, check=True)
    return np.frombuffer(r.stdout, '<f4').astype(float)
def lp(x, f): return sosfiltfilt(butter(2, f / (SR / 2), 'low', output='sos'), x)
def hp(x, f): return sosfilt(butter(2, f / (SR / 2), 'high', output='sos'), x)
def pitch(x, k): return np.interp(np.arange(int(len(x) / k)) * k, np.arange(len(x)), x)   # k < 1: lower, a little longer
def trim(x):
    on = np.nonzero(np.abs(x) > np.abs(x).max() * .01)[0]
    x = x[max(0, on[0] - 30):min(len(x), on[-1] + int(.02 * SR))].copy()
    f = min(len(x) // 3, int(.012 * SR))
    x[-f:] *= np.linspace(1, 0, f)
    return x
def loud(x):   # the loudest 10 ms, so that short sounds compare fairly
    w = int(.010 * SR)
    return np.sqrt(np.convolve(x ** 2, np.ones(w) / w, 'same').max() + 1e-12)
def lev(x, level): return x * level / loud(x)
def add(d, x, at, g=1.0):
    i = int(at * SR)
    e = min(len(d), i + len(x))
    d[i:e] += x[:e - i] * g
def rounder(x, f, k, attack):   # duller, lower, with a softer start
    x = pitch(hp(lp(x, f), 110), k).copy()
    n = int(SR * attack)
    x[:n] *= np.sin(np.linspace(0, np.pi / 2, n)) ** 2
    return x
def write(what, choice, x):
    x = np.concatenate([x, np.zeros(int(.03 * SR))]) * GAIN[what]
    x *= min(1.0, .89 / np.abs(x).max())
    with wave.open(os.path.join(OUT, f'{what}_{choice}.wav'), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(SR)
        w.writeframes((x * 32767).astype('<i2').tobytes())


KEY, SPACE, DELETE = (trim(load(f'ogg/Keypress{n}.ogg')) for n in ('Standard', 'Spacebar', 'Delete'))
CLICK, NOTE = trim(load('material/ogg/camera_click.ogg')), trim(load('ogg/InCallNotification.ogg'))
BUBBLES = {'light': (620, 1080, .013, .45), 'round': (430, 820, .019, .40), 'deep': (300, 560, .026, .40)}


def bubble(f0, f1, decay, touch, k=1.0, down=False):
    """An air bubble: a round tone that glides up as it dies away, with the touch of Android's key under it."""
    t = np.arange(int(SR * (decay * 7 + .01))) / SR
    a, b = ((f1, f0) if down else (f0, f1))
    p = 2 * np.pi * np.cumsum(b * k + (a - b) * k * np.exp(-t / (decay * 1.1))) / SR
    e = (1 - np.exp(-t / .0018)) * np.exp(-t / decay)
    x = np.sin(p) * e + .12 * np.sin(2 * p) * e * np.exp(-t / (decay * .5))
    key = lp(KEY, 1500)
    key = key * touch / loud(key) * loud(x)
    n = min(len(x), len(key))
    x[:n] += key[:n]
    return x


def typing(seed, key, space, delete):
    """3.2 s of two thumbs on the glass: words, spaces and a correction, no two touches quite alike."""
    r = np.random.default_rng(seed)
    o = np.zeros(int(SR * 3.2))
    at = .02
    for wi, word in enumerate((4, 6, 3, 5, 7)):
        for _ in range(word):
            if at < 2.95: add(o, key(r), at)
            at += r.uniform(.095, .155)
        if wi == 1:
            at += .12
            for _ in range(2):
                add(o, delete(r), at)
                at += .14
        if at < 2.95: add(o, space(r), at)
        at += r.uniform(.14, .26)
    return o


def shutter(f, k, body=0.0):
    """The recorded mechanical shutter (camera_click.wav), its harsh top taken off; body: some of the soft click under it."""
    x = np.concatenate([load('camera_click.wav'), np.zeros(int(.02 * SR))])
    q = int(.03 * SR)
    e = np.nonzero(np.abs(x) > 0)[0][-1]
    x[e - q:e + 1] *= np.linspace(1, 0, q + 1) ** 2
    x = pitch(hp(lp(x, f), 130), k)
    if body:
        b = lp(CLICK, 900)
        y = np.zeros(max(len(x), len(b) + int(.02 * SR)))
        y[:len(x)] = lev(x, 1)
        add(y, lev(b, body), .012)
        x = y
    x[:88] *= np.linspace(0, 1, 88)
    return x


os.makedirs(OUT, exist_ok=True)
for i, (name, (f0, f1, d, m)) in enumerate(BUBBLES.items()):
    def hit(level, k, down=False):
        return lambda r: lev(bubble(f0, f1, d, m, k * (1 + r.uniform(-.07, .07)), down), level * r.uniform(.75, 1))
    write('typing', name, typing(61 + i, hit(.10, 1), hit(.105, .78), hit(.085, .92, True)))
    write('tap', name, lev(bubble(f0, f1, d, m, .95), .10))
    for n, (k, level) in enumerate(((1, .10), (.95, .09), (1.05, .095), (.98, .085), (1.03, .10), (.80, .10)), 1):   # single keys, the last a space bar
        write('key', f'{name}_{n}', lev(bubble(f0, f1, d, m, k), level))
def tap(x, level): return lambda r: lev(pitch(x, 1 + r.uniform(-.012, .012)), level * r.uniform(.78, 1))
write('typing', 'android', typing(31, tap(KEY, .10), tap(SPACE, .11), tap(DELETE, .085)))
for n, (x, k, level) in enumerate(((KEY, 1, .10), (KEY, .985, .09), (KEY, 1.015, .095), (KEY, .99, .085), (KEY, 1.01, .10), (SPACE, 1, .10)), 1):
    write('key', f'android_{n}', lev(pitch(x, k), level))
write('tap', 'android', lev(trim(load('ogg/Effect_Tick.ogg')), .10))
write('camera', 'soft', lev(shutter(2600, .94), .15))
write('camera', 'warm', lev(shutter(3600, .96, .55), .15))
write('camera', 'clear', lev(shutter(5200, 1), .15))
write('camera', 'android', lev(CLICK, .15))
two = np.zeros(int(SR * .42))
add(two, lev(bubble(430, 760, .030, .2), .09), .002)
add(two, lev(bubble(640, 1100, .036, .2), .10), .095)
write('sent', 'bubbles', two)
write('sent', 'android', lev(NOTE, .10))
write('sent', 'muted', lev(trim(load('ogg/NFCSuccess.ogg')), .10))
write('sent', 'velvet', lev(rounder(NOTE, 900, .80, .008), .10))
print('sounds written to', OUT)
