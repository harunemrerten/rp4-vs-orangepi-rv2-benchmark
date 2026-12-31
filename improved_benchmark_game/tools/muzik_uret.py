#!/usr/bin/env python3
"""Cozy fon muziklerini ve yetenek seslerini sentezler, Kenney (CC0) vurus seslerini donusturur.

Yalnizca gelistirme PC'sinde calisir (numpy, scipy, ffmpeg ister); ciktilar assets/ altinda hazirdir.
Muzikler IMA-ADPCM WAV: SDL_LoadWAV dogrudan acar, cihazda ogg/mp3 kutuphanesi gerekmez.

    python3 tools/muzik_uret.py <assets_tat_is_not_yet_used klasoru>
"""
import os, subprocess, sys, tempfile, wave
import numpy as np
from scipy.signal import butter, sosfilt

SR = 32000
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets')
if len(sys.argv) != 2: sys.exit(__doc__)
SRC = sys.argv[1]
rng = np.random.default_rng(490)
hz = lambda m: 440.0 * 2 ** ((m - 69) / 12)


def lp(x, f, order=2): return sosfilt(butter(order, f, fs=SR, output='sos'), x)
def hp(x, f, order=2): return sosfilt(butter(order, f, 'high', fs=SR, output='sos'), x)


# ---- calgilar -------------------------------------------------------------------------------
def kalimba(m, dur=1.8):
    t = np.arange(int(SR * dur)) / SR; f = hz(m)
    x = np.sin(2*np.pi*f*t) * np.exp(-t*3.2) + .28*np.sin(2*np.pi*f*2.0*t)*np.exp(-t*6) + .12*np.sin(2*np.pi*f*5.4*t)*np.exp(-t*22)
    return x * np.minimum(1, t / .003)


def celesta(m, dur=2.6):
    t = np.arange(int(SR * dur)) / SR; f = hz(m)
    x = np.sin(2*np.pi*f*t) * np.exp(-t*2.0) + .22*np.sin(2*np.pi*f*3*t)*np.exp(-t*5) + .10*np.sin(2*np.pi*f*4*t)*np.exp(-t*7)
    return x * np.minimum(1, t / .004)


def pluck(m, dur=1.6, bright=.5):                       # Karplus-Strong: ukulele benzeri
    n = int(SR * dur); p = max(2, int(round(SR / hz(m)))); buf = lp(rng.uniform(-1, 1, p), 1800 + 5000 * bright)
    buf -= buf.mean(); out = np.empty(n); k = 0.996
    for i in range(0, n, p):
        seg = buf[:min(p, n - i)]; out[i:i+len(seg)] = seg
        buf = k * (.5 * buf + .5 * np.roll(buf, 1))
    return out * 1.6 / (np.abs(out).max() + 1e-9) * np.exp(-np.arange(n) / SR * 1.2)


def flute(m, dur):
    t = np.arange(int(SR * (dur + .15))) / SR; f = hz(m)
    vib = .006 * np.sin(2*np.pi*5.1*t) * np.clip((t - .18) * 4, 0, 1)
    ph = 2*np.pi*f*(t + np.cumsum(vib) / SR)
    env = np.minimum(1, t / .05) * np.clip((dur + .15 - t) / .15, 0, 1)
    return (np.sin(ph) + .16*np.sin(2*ph) + .05*np.sin(3*ph)) * env


def pad(m, dur):
    t = np.arange(int(SR * (dur + .8))) / SR; f = hz(m)
    x = sum(np.sin(2*np.pi*f*d*t + p) + .3*np.sin(4*np.pi*f*d*t + p) for d, p in ((.997, 0), (1, 1), (1.003, 2)))
    return x / 3 * np.minimum(1, t / .7) * np.clip((dur + .8 - t) / .8, 0, 1)


def bass(m, dur):
    t = np.arange(int(SR * dur)) / SR; f = hz(m)
    return (np.sin(2*np.pi*f*t) + .25*np.sin(4*np.pi*f*t)) * np.minimum(1, t/.012) * np.exp(-t*1.6) * np.clip((dur - t)/.05, 0, 1)


def kick():
    t = np.arange(int(SR*.25))/SR; return np.sin(2*np.pi*(48*t + 60*(1-np.exp(-t*30))/30)) * np.exp(-t*16)
def shaker(d=.07):
    t = np.arange(int(SR*d))/SR; return hp(rng.normal(0, .4, len(t)), 5000) * np.exp(-t*60) * np.minimum(1, t/.01)
def rim():
    t = np.arange(int(SR*.12))/SR; return lp(rng.normal(0, .8, len(t)), 2600)*np.exp(-t*55) + .4*np.sin(2*np.pi*420*t)*np.exp(-t*60)


class Song:
    """Nota kuyruklari dongunun basina sarilir ve yanki dairesel uygulanir -> dikissiz dongu."""
    def __init__(s, bpm, bars, beats=4):
        s.b = 60 / bpm; s.beats = beats; s.n = int(round(bars * beats * s.b * SR)); s.x = np.zeros((s.n, 2)); s.wet = np.zeros((s.n, 2))
    def add(s, beat, sig, vol, pan=0.0, wet=.3):
        i = (int(beat * s.b * SR) + np.arange(len(sig))) % s.n
        for c, g in ((0, np.cos((pan + 1) * np.pi / 4)), (1, np.sin((pan + 1) * np.pi / 4))):
            np.add.at(s.x[:, c], i, sig * vol * g); np.add.at(s.wet[:, c], i, sig * vol * g * wet)
    def save(s, name, level=.20):
        t = np.arange(int(SR * 1.8)) / SR
        for c in (0, 1):
            ir = lp(rng.normal(0, 1, len(t)), 3800) * np.exp(-t * 3.6); ir[:int(SR*.012)] = 0; ir /= np.sqrt((ir**2).sum())
            s.x[:, c] += np.fft.irfft(np.fft.rfft(s.wet[:, c]) * np.fft.rfft(ir, s.n), s.n) * .8
        y = s.x * level / np.sqrt((s.x ** 2).mean()); y = np.tanh(y * 1.1) / 1.1
        write(f'music/{name}', y, adpcm=True); print(f'{name}: {s.n/SR:.1f} sn, tepe {np.abs(y).max():.2f}')


def write(name, y, adpcm=False, rate=SR):
    d = (np.clip(y, -1, 1) * 32000).astype('<i2')
    with tempfile.NamedTemporaryFile(suffix='.wav') as f:
        w = wave.open(f.name, 'wb'); w.setnchannels(1 if d.ndim == 1 else 2); w.setsampwidth(2); w.setframerate(rate); w.writeframes(d.tobytes()); w.close()
        subprocess.run(['ffmpeg', '-y', '-v', 'error', '-i', f.name, '-map_metadata', '-1', '-fflags', '+bitexact', '-flags:a', '+bitexact',
                        '-c:a', 'adpcm_ima_wav' if adpcm else 'pcm_s16le', f'{OUT}/{name}.wav'], check=True)


# ---- parcalar -------------------------------------------------------------------------------
def menu():                                             # sicak, yavas; do majör
    s = Song(80, 16); C = [(48, 52, 55, 59), (45, 52, 55, 60), (41, 53, 57, 60), (43, 50, 55, 59)]
    mel = [(0, 76, 1.5), (1.5, 74, .5), (2, 72, 2), (4, 71, 1), (5, 72, 1), (6, 67, 2), (8, 69, 1.5), (9.5, 72, .5), (10, 77, 2), (12, 76, 1), (13, 74, 1), (14, 74, 2),
           (16, 79, 1.5), (17.5, 76, .5), (18, 72, 2), (20, 76, 1), (21, 74, 1), (22, 72, 2), (24, 69, 1), (25, 72, 1), (26, 74, 1), (27, 76, 1), (28, 74, 3)]
    for bar in range(16):
        c = C[bar % 4]; b = bar * 4
        for n in c[1:]: s.add(b, pad(n, 4*s.b), .10, wet=.5)
        s.add(b, bass(c[0]-12 if c[0] > 45 else c[0], 2*s.b), .5, wet=.05); s.add(b+2.5, bass(c[0]-12 if c[0] > 45 else c[0], 1.4*s.b), .3, wet=.05)
        for i, k in enumerate((0, 2, 3, 1, 2, 3, 1, 2)): s.add(b + i*.5, kalimba(c[k]+12), .20 + .05*(i % 4 == 0), pan=-.35 + .1*i, wet=.4)
    for rep in (0, 32):
        for t, n, d in mel: s.add(rep + t, (celesta(n) if rep else kalimba(n+0)), .34, pan=.2, wet=.6)
    s.save('menu')


def zindan():                                           # merakli, hafif lo-fi; re dorian
    s = Song(92, 24); C = [(38, 53, 57, 60), (43, 53, 58, 62), (36, 52, 55, 60), (45, 52, 55, 60)]
    mel = [(0, 74, 1), (1, 77, .5), (1.5, 76, .5), (2, 72, 1.5), (4, 74, 1), (5.5, 70, .5), (6, 69, 2), (8, 67, 1), (9, 72, .5), (9.5, 74, .5), (10, 76, 1.5), (12, 72, .5), (12.5, 74, .5), (13, 69, 2)]
    for bar in range(24):
        c = C[bar % 4]; b = bar * 4
        for n in c[1:]: s.add(b, pad(n, 4*s.b), .07, wet=.5)
        for t, d in ((0, 1), (1.5, .5), (2.5, 1)): s.add(b+t, bass(c[0], d*s.b*1.3), .5, wet=.04)
        for i, k in enumerate((1, 3, 2, 3, 1, 3, 2, 3)): s.add(b + i*.5 + (.06 if i % 2 else 0), pluck(c[k]+12, .7, .15), .13, pan=.4 if i % 2 else -.4, wet=.4)
        if bar >= 4:
            s.add(b, kick(), .55, wet=0); s.add(b+2.5, kick(), .4, wet=0)
            for q in (1, 3): s.add(b+q, rim(), .22, wet=.2)
            for i in range(8): s.add(b + i*.5 + (.06 if i % 2 else 0), shaker(), .10 + .04*(i % 2), pan=.25, wet=.1)
    for r in (4, 8, 16, 20):
        for t, n, d in mel: s.add(r*4 + t, kalimba(n + (12 if r in (8, 20) and t >= 8 else 0)), .36, pan=-.1, wet=.55)
    s.save('zindan')


def koy():                                              # gunesli kir havasi; sol majör
    s = Song(104, 28); C = [(43, 55, 59, 62, 67), (40, 55, 59, 64, 67), (36, 55, 60, 64, 67), (38, 54, 57, 62, 66)]
    A = [(0, 71, 1), (1, 74, 1), (2, 79, 1.5), (3.5, 78, .5), (4, 76, 1.5), (5.5, 74, .5), (6, 71, 2), (8, 72, 1), (9, 76, 1), (10, 79, 1), (11, 76, 1), (12, 74, 3)]
    B = [(0, 79, 1.5), (1.5, 81, .5), (2, 83, 2), (4, 79, 1), (5, 76, 1), (6, 74, 2), (8, 76, 1), (9, 74, .5), (9.5, 72, .5), (10, 71, 1), (11, 72, 1), (12, 69, 1.5), (13.5, 71, .5), (14, 67, 2)]
    for bar in range(28):
        c = C[bar % 4]; b = bar * 4
        s.add(b, bass(c[0], 1.6*s.b), .5, wet=.05); s.add(b+2, bass(c[0]+7 if c[0] < 42 else c[0]-5, 1.6*s.b), .4, wet=.05)
        for t, v in ((0, .16), (1, .12), (1.5, .10), (2.5, .13), (3, .12), (3.5, .09)):
            for i, n in enumerate(c[1:]): s.add(b + t + i*.018, pluck(n+12, .9, .5), v, pan=-.3, wet=.25)
        for i in range(8): s.add(b + i*.5, shaker(.05), .07 + .05*(i % 2), pan=.4, wet=.1)
        if bar % 2 == 1: s.add(b+3, rim(), .12, wet=.3)
    for r, m in ((4, A), (8, B), (12, A), (20, B), (24, A)):
        for t, n, d in m:
            s.add(r*4 + t, flute(n, d*s.b*.92), .22, pan=.25, wet=.55)
            if r >= 12: s.add(r*4 + t, kalimba(n), .16, pan=-.2, wet=.5)
    s.save('koy')


def gece():                                             # yildizli ninni; fa majör, 3/4
    s = Song(96, 40, 3); C = [(41, 57, 60, 64), (38, 57, 60, 65), (46, 58, 62, 65), (36, 58, 60, 64)]
    mel = [(0, 81, 2), (2, 79, 1), (3, 77, 3), (6, 74, 2), (8, 77, 1), (9, 79, 3), (12, 81, 2), (14, 84, 1), (15, 81, 3), (18, 82, 1), (19, 81, 1), (20, 79, 1), (21, 76, 3)]
    for bar in range(40):
        c = C[bar % 4]; b = bar * 3
        for n in c[1:]: s.add(b, pad(n, 3*s.b), .11, wet=.6)
        s.add(b, bass(c[0], 2.8*s.b), .42, wet=.1)
        for i, k in enumerate((1, 2, 3)): s.add(b + i, celesta(c[k]+12, 1.8), .13, pan=(-.5, 0, .5)[i], wet=.7)
        if bar % 4 == 3: s.add(b + 1.5, celesta(c[3]+24, 2), .07, pan=.6, wet=1)
    for r in (8, 16, 24, 32):
        for t, n, d in mel: s.add(r*3 + t, celesta(n) if r != 24 else flute(n-12, d*s.b*.95), .30 if r != 24 else .2, pan=.1, wet=.7)
    s.save('gece')


# ---- efektler (48 kHz, mono) ----------------------------------------------------------------
def sfx():
    R = 48000; t = lambda d: np.arange(int(R*d))/R
    def filt(x, f, kind='low'): return sosfilt(butter(2, f, kind, fs=R, output='sos'), x)
    x = t(.30); n = rng.normal(0, 1, len(x)); write('sfx/ates', .8*(filt(n, 1400)*np.exp(-x*13)*np.minimum(1, x/.012) + .35*np.sin(2*np.pi*(320*x-380*x*x))*np.exp(-x*12)), rate=R)
    x = t(.9); write('sfx/buz', .30*sum(np.sin(2*np.pi*f*x+p)*np.exp(-x*d) for f, d, p in ((1568, 5, 0), (2093, 6, 1), (2637, 7, 2), (3520, 9, 3)))*np.minimum(1, x/.004), rate=R)
    x = t(.28); write('sfx/isinlan', .45*np.sin(2*np.pi*(260*x + 1500*x*x))*np.sin(np.pi*np.minimum(1, x/.28))**1.2, rate=R)
    x = t(.7); n = rng.normal(0, 1, len(x)); write('sfx/cember', .9*filt(n, 700)*np.exp(-x*5)*np.minimum(1, x/.03) + .4*np.sin(2*np.pi*70*x)*np.exp(-x*6), rate=R)
    def notes(ns, step, dec, g=.4):
        L = int(R*(step*len(ns)+.35)); y = np.zeros(L)
        for i, m in enumerate(ns):
            a = int(R*step*i); q = np.arange(L-a)/R; y[a:] += g*(np.sin(2*np.pi*hz(m)*q)+.25*np.sin(4*np.pi*hz(m)*q))*np.exp(-q*dec)*np.minimum(1, q/.003)
        return y
    write('sfx/mucevher', notes((88, 95), .05, 18, .3), rate=R); write('sfx/iksir', notes((76, 79, 84), .07, 9, .3), rate=R)
    write('sfx/asama', notes((67, 72, 76, 79), .11, 6, .28), rate=R); write('sfx/bitti', notes((72, 76, 79, 84, 79, 84), .13, 5, .28), rate=R)
    write('sfx/sec', notes((79,), .03, 30, .3), rate=R); write('sfx/onay', notes((79, 86), .06, 20, .3), rate=R)
    write('sfx/sayac', notes((72,), .05, 14, .35), rate=R); write('sfx/oldu', notes((64, 60, 55), .16, 6, .35), rate=R)
    for name, src, vol in (('vurus', 'kenney_impact-sounds/Audio/impactSoft_medium_001.ogg', 1.0), ('patla', 'kenney_impact-sounds/Audio/impactSoft_heavy_002.ogg', 1.3),
                           ('hasar', 'kenney_impact-sounds/Audio/impactPunch_medium_001.ogg', 1.0), ('balcik', 'kenney_rpg-audio/Audio/cloth2.ogg', 1.2)):
        subprocess.run(['ffmpeg', '-y', '-v', 'error', '-i', f'{SRC}/{src}', '-map_metadata', '-1', '-fflags', '+bitexact', '-flags:a', '+bitexact', '-ac', '1', '-ar', str(R), '-af', f'volume={vol}', '-c:a', 'pcm_s16le', f'{OUT}/sfx/{name}.wav'], check=True)


menu(); zindan(); koy(); gece(); sfx()
