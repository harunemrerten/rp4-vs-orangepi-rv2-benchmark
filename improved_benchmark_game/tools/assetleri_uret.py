#!/usr/bin/env python3
"""Oyunun gorsel assetlerini uretir (yalnizca gelistirme PC'sinde calisir).

Kaynak: Kenney "Tiny Dungeon", "Roguelike/RPG pack", "UI Pack Adventure" (hepsi CC0).
Cikti : assets/ altindaki PNG'ler, haritalar ve font atlaslari. Bunlar depoda hazirdir;
        bu scripti yalnizca harita/gorsel degistirmek istersen calistir.

    python3 tools/assetleri_uret.py <assets_tat_is_not_yet_used klasoru>

Haritalar once buyuk bir resim olarak cizilir, sonra 16x16 parcalara bolunup tekrar edenler
atilir. Boylece oyun kodu "atlas + indeks tablosu" disinda bir sey bilmek zorunda kalmaz.
"""
import math, os, random, sys
import xml.etree.ElementTree as ET
from collections import deque
from PIL import Image, ImageDraw, ImageFont

T = 16
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'assets')
if len(sys.argv) != 2:
    sys.exit(__doc__)
SRC = sys.argv[1]
TD = Image.open(f'{SRC}/kenney_tiny_dungeon/Tilemap/tilemap_packed.png').convert('RGBA')
RL = Image.open(f'{SRC}/kenney_roguelike_rps_pack/Spritesheet/roguelikeSheet_transparent.png').convert('RGBA')


def td(c, r): return TD.crop((c * T, r * T, c * T + T, r * T + T))
def rl(c, r): return RL.crop((c * 17, r * 17, c * 17 + T, r * 17 + T))


class Map:
    """base: opak zemin, over: karakterlerin ustune cizilen katman (agac tepesi, cati)."""

    def __init__(s, name, w, h):
        s.name, s.w, s.h = name, w, h
        s.base = Image.new('RGBA', (w * T, h * T), (0, 0, 0, 255))
        s.over = Image.new('RGBA', (w * T, h * T))
        s.solid = [[0] * w for _ in range(h)]
        s.lights = []          # x, y (piksel), yaricap, tur
        s.start = (w // 2, h // 2)

    def put(s, img, x, y, over=False):
        if 0 <= x < s.w and 0 <= y < s.h:
            (s.over if over else s.base).alpha_composite(img, (x * T, y * T))

    def block(s, x, y, v=1):
        if 0 <= x < s.w and 0 <= y < s.h:
            s.solid[y][x] = v

    def free(s, x, y): return 0 <= x < s.w and 0 <= y < s.h and not s.solid[y][x]

    def seal_unreachable(s):
        seen = {s.start}; q = deque([s.start])
        assert s.free(*s.start), (s.name, 'baslangic kapali')
        while q:
            x, y = q.popleft()
            for a, b in ((x+1, y), (x-1, y), (x, y+1), (x, y-1)):
                if s.free(a, b) and (a, b) not in seen:
                    seen.add((a, b)); q.append((a, b))
        for y in range(s.h):
            for x in range(s.w):
                if (x, y) not in seen: s.solid[y][x] = 1
        return len(seen)

    def save(s):
        n = s.seal_unreachable()
        atlas, index = [], {}

        def add(im):
            k = im.tobytes()
            if k not in index: index[k] = len(atlas); atlas.append(im)
            return index[k]
        empty = Image.new('RGBA', (T, T)).tobytes()
        base, over = [], []
        for y in range(s.h):
            for x in range(s.w):
                box = (x*T, y*T, x*T+T, y*T+T)
                base.append(add(s.base.crop(box)))
                o = s.over.crop(box)
                over.append(-1 if o.tobytes() == empty else add(o))
        cols = 16; rows = (len(atlas) + cols - 1) // cols
        im = Image.new('RGBA', (cols * T, rows * T))
        for i, t in enumerate(atlas): im.paste(t, (i % cols * T, i // cols * T))
        im.save(f'{OUT}/maps/{s.name}.png', optimize=True)
        with open(f'{OUT}/maps/{s.name}.map', 'w') as f:
            f.write(f'{s.w} {s.h} {s.start[0]} {s.start[1]} {len(s.lights)}\n')
            for l in s.lights: f.write('%d %d %d %d\n' % l)
            for name, v in (('base', base), ('over', over), ('solid', [c for r in s.solid for c in r])):
                for y in range(s.h): f.write(' '.join(map(str, v[y*s.w:(y+1)*s.w])) + '\n')
        print(f'{s.name}: {s.w}x{s.h}, {len(atlas)} tile, {n} yurunebilir kare')
        full = s.base.copy(); full.alpha_composite(s.over)
        return full


# ---------------------------------------------------------------- 1) Zindan (CPU testi)
def dungeon():
    # '#' duvar, '.' zemin. Pac-Man gibi dongulu koridorlar + odalar; cikmaz sokak yok.
    half = [
        "######################",
        "######################",
        "##........####........",
        "##........####........",
        "##..####....##..####..",
        "##..####....##..####..",
        "##..####..............",
        "##........####........",
        "##........####..######",
        "####..########..######",
        "####..########..######",
        "##..............##....",
        "##..............##....",
        "##..######..##........",
        "##..######..##........",
        "##..######..##..##....",
        "##..........##..######",
        "##..........##..######",
        "####..####............",
        "####..####............",
        "####..####..######..##",
        "##..........######..##",
        "##..........######..##",
        "##..####..............",
        "##..####..............",
        "##..####..####..####..",
        "##........####..####..",
        "##........####........",
        "######################",
        "######################",
    ]
    rows = [r + r[::-1] for r in half]
    w, h = len(rows[0]), len(rows)
    m = Map('zindan', w, h)
    wall = [[c == '#' for c in r] for r in rows]
    W = lambda x, y: True if not (0 <= x < w and 0 <= y < h) else wall[y][x]
    face = lambda x, y: W(x, y) and y + 1 < h and not W(x, y + 1)       # on yuzu gorunen duvar
    opn = lambda x, y: (not W(x, y)) or face(x, y)
    rnd = random.Random(4)
    dark = td(0, 0)

    def strip(dst, src, box): dst.paste(src.crop(box), box[:2])
    for y in range(h):
        for x in range(w):
            if not W(x, y):
                up = W(x, y - 1); le = W(x - 1, y)
                t = td(2, 4) if up else td(0, 4)
                if not up and rnd.random() < .10: t = td(1, 4)
                if not up and le and W(x - 1, y - 1): pass
                m.put(t, x, y)
                if not up and rnd.random() < .04: m.put(td(6, 3), x, y)
                continue
            m.block(x, y)
            if face(x, y):
                l, r = W(x-1, y) and face(x-1, y) or W(x-1, y), W(x+1, y)
                m.put(td(4, 3) if l and r else td(9, 4) if r else td(11, 4) if l else td(10, 4), x, y)
                continue
            t = dark.copy()
            if rnd.random() < .12 and all(not opn(x+a, y+b) for a in (-1, 0, 1) for b in (-1, 0, 1)):
                t = td(0, 1) if rnd.random() < .6 else td(0, 2)
            N, S, Wt, E = opn(x, y-1), opn(x, y+1), opn(x-1, y), opn(x+1, y)
            if E: strip(t, td(1, 1), (10, 0, 16, 16))
            if Wt: strip(t, td(3, 1), (0, 0, 6, 16))
            if N: strip(t, td(2, 2), (0, 0, 16, 16) if not (E or Wt) else (6 if Wt else 0, 0, 10 if E else 16, 10))
            if S: strip(t, td(2, 0), (6 if Wt else 0, 8, 10 if E else 16, 16))
            if N and Wt: strip(t, td(4, 0), (0, 0, 8, 8))
            if N and E: strip(t, td(5, 0), (8, 0, 16, 8))
            if S and Wt: strip(t, td(4, 1), (0, 8, 8, 16))
            if S and E: strip(t, td(5, 1), (8, 8, 16, 16))
            if not N and not Wt and opn(x-1, y-1): strip(t, td(3, 2), (0, 0, 6, 8))
            if not N and not E and opn(x+1, y-1): strip(t, td(1, 2), (10, 0, 16, 8))
            if not S and not Wt and opn(x-1, y+1): strip(t, td(3, 0), (0, 8, 6, 16))
            if not S and not E and opn(x+1, y+1): strip(t, td(1, 0), (10, 8, 16, 16))
            m.put(t, x, y)
    # duvar suslemeleri + mesaleler
    faces = [(x, y) for y in range(h) for x in range(w)
             if face(x, y) and face(x-1, y) and face(x+1, y)]
    for i, (x, y) in enumerate(faces):
        k = i % 7
        if k == 1: m.put(td(5, 2), x, y); m.lights.append((x*T+8, y*T+10, 60, 0))
        elif k == 4: m.put(td(4, 2), x, y)
        elif k == 6 and rnd.random() < .5: m.put(td(8, 1), x, y); m.put(td(8, 3), x, y + 1)
    # ortadaki odaya sandik/varil
    for x, y, t in ((16, 2, td(10, 6)), (27, 2, td(10, 6)), (2, 11, td(5, 7)), (41, 11, td(5, 7)),
                    (18, 11, td(3, 5)), (25, 11, td(3, 5)), (10, 26, td(0, 6)), (33, 26, td(0, 6))):
        if m.free(x, y): m.put(t, x, y); m.block(x, y)
    m.start = (21, 18)
    return m


# ---------------------------------------------------------------- 2) Koy (RAM testi)
def village():
    # Kenney'nin ornek haritasindan 38x34'luk koy kesiti; cevresi agacla kapatilir.
    r = ET.parse(f'{SRC}/kenney_roguelike_rps_pack/Map/sample_map.tmx').getroot()
    W = int(r.get('width'))
    layers = []
    for l in r.findall('layer'):
        d = l.find('data')
        if d.get('encoding') == 'csv': v = [int(a) for a in d.text.replace('\n', '').split(',') if a.strip()]
        elif d.get('encoding') == 'base64':
            import base64, gzip, struct, zlib
            b = base64.b64decode(d.text.strip())
            b = zlib.decompress(b) if d.get('compression') == 'zlib' else gzip.decompress(b) if d.get('compression') == 'gzip' else b
            v = struct.unpack('<%dI' % (len(b) // 4), b)
        else: v = [int(t.get('gid', 0)) for t in d.findall('tile')]
        layers.append(v)
    ox, oy, bx, by = 16, 13, 2, 2
    cw, ch = 39, 35
    m = Map('koy', cw + 2 * bx, ch + 2 * by)
    for y in range(m.h):
        for x in range(m.w): m.put(rl(5, 1 if (x * 7 + y * 3) % 5 else 0), x, y)
    walk_ground = {(c, r_) for c in range(5, 10) for r_ in range(7, 25)} | {(5, 0), (5, 1), (6, 0), (6, 1), (7, 0), (7, 1), (8, 0), (8, 1), (9, 0), (9, 1)}
    deco = {(22, 10), (22, 11), (28, 9), (29, 9), (30, 9), (31, 9), (25, 11), (28, 10), (28, 11)}   # cicek/ot
    top_of = {(c, 10) for c in list(range(13, 19)) + [23]}
    for y in range(ch):
        for x in range(cw):
            X, Y = x + bx, y + by
            for li, v in enumerate(layers):
                g = (v[(y + oy) * W + x + ox] & 0x1fffffff) - 1
                if g < 0: continue
                c, r_ = g % 57, g // 57
                if li == 0:
                    m.put(rl(c, r_), X, Y)
                    if c <= 4 and r_ <= 5: m.block(X, Y)
                    continue
                if (c, r_) in top_of: m.put(rl(c, r_), X, Y, over=True); continue
                m.put(rl(c, r_), X, Y)
                if (c, r_) in deco or (c, r_) in walk_ground: continue
                m.block(X, Y)
                if (c, r_) in ((14, 8), (15, 8)): m.lights.append((X*T+8, Y*T+8, 80, 0))
    rnd = random.Random(7)

    def tree(x, y, c):
        m.put(rl(c, 11), x, y); m.block(x, y); m.put(rl(c, 10), x, y - 1, over=True)
    for x in range(m.w):
        for y in (1, m.h - 1):
            if not m.solid[y][x]: tree(x, y, rnd.choice((13, 16, 16)))
        m.block(x, 0)
    for y in range(2, m.h - 1):
        for x in (0, m.w - 1):
            if not m.solid[y][x]: tree(x, y, rnd.choice((13, 16, 16)))
    # sol taraftaki sik ormani biraz sonbahar renkleriyle canlandir
    for _ in range(26):
        x, y = rnd.randrange(3, m.w - 3), rnd.randrange(3, m.h - 3)
        if m.free(x, y): m.put(rl(*rnd.choice(((22, 10), (22, 11), (28, 9), (29, 9), (30, 9), (31, 9)))), x, y)
    m.start = (22, 29)
    return m


# ---------------------------------------------------------------- 3) Gece ormani (grafik testi)
def forest():
    w, h = 46, 36
    m = Map('gece', w, h)
    rnd = random.Random(12)
    for y in range(h):
        for x in range(w): m.put(rl(5, 0 if rnd.random() < .2 else 1), x, y)
    P = set()                                      # toprak yollar (2 genislik)

    def hline(x0, x1, y): P.update((x, yy) for x in range(x0, x1 + 1) for yy in (y, y + 1))
    def vline(x, y0, y1): P.update((xx, y) for y in range(y0, y1 + 1) for xx in (x, x + 1))
    hline(4, 41, 6); hline(4, 41, 28); vline(4, 6, 29); vline(40, 6, 29)
    hline(4, 41, 17); vline(14, 6, 29); vline(30, 6, 29)
    P.update((x, y) for x in range(19, 27) for y in range(14, 22))             # orta meydan
    vline(22, 6, 29)

    def path_tile(x, y):
        I = lambda a, b: (x + a, y + b) in P
        n, s, e, o = I(0, -1), I(0, 1), I(1, 0), I(-1, 0)
        if n and s and e and o:
            if not I(1, 1): return 5, 9
            if not I(-1, 1): return 6, 9
            if not I(1, -1): return 5, 10
            if not I(-1, -1): return 6, 10
            return 8, 10
        c = 7 if not o else 9 if not e else 8
        r_ = 9 if not n else 11 if not s else 10
        return c, r_
    for x, y in P: m.put(rl(*path_tile(x, y)), x, y)

    def pond(x0, y0, pw, ph):
        for j in range(ph):
            for i in range(pw):
                c = 2 if i == 0 else 4 if i == pw - 1 else 3
                r_ = 0 if j == 0 else 2 if j == ph - 1 else 1
                m.put(rl(c, r_), x0 + i, y0 + j); m.block(x0 + i, y0 + j)
        m.put(rl(25, 11), x0 + 1, y0 + 1); m.put(rl(28, 10), x0 + pw - 2, y0 + ph - 2)
        m.lights.append(((x0 + pw / 2) * T, (y0 + ph / 2) * T, 70, 1))

    def obj(x, y, c, r_, light=None):
        m.put(rl(c, r_), x, y); m.block(x, y)
        if light is not None: m.lights.append((x*T+8, y*T+8, light, 0))

    def tent(x, y, c):
        for j in range(2):
            for i in range(2): m.put(rl(c + i, 10 + j), x + i, y + j); m.block(x + i, y + j)

    def tree(x, y, c):
        m.put(rl(c, 11), x, y); m.block(x, y); m.put(rl(c, 10), x, y - 1, over=True)
    pond(7, 10, 6, 5); pond(33, 21, 6, 5)
    tent(8, 20, 46); tent(11, 22, 48); obj(8, 23, 14, 8, 110)
    tent(33, 9, 48); tent(36, 11, 46); obj(35, 13, 15, 8, 110)
    for x, y in ((19, 14), (26, 14), (19, 21), (26, 21)): obj(x, y, 17, 8, 75)    # mesaleler
    for x, y in ((17, 8), (28, 8), (17, 26), (28, 26), (12, 16), (33, 19)): obj(x, y, 18, 7, 65)
    for x, y in ((17, 11), (18, 11), (26, 11), (27, 11)): obj(x, y, 52, 10)       # mezarlar
    for x, y in ((17, 24), (27, 24)): obj(x, y, 48, 2)
    obj(20, 24, 50, 11); obj(20, 23, 50, 10)
    for y in range(h):
        for x in range(w):
            if x in (0, w - 1) or y in (0, h - 1): m.block(x, y)
            if x in (0, 1, w - 1, w - 2) or y in (1, 2, h - 1, h - 2):
                if y > 0: tree(x, y, rnd.choice((15, 18, 18, 14, 17)))
            elif (x, y) not in P and m.free(x, y) and (x, y + 1) not in P or 0:
                near = any((x + a, y + b) in P for a in (-1, 0, 1) for b in (-1, 0, 1, 2))
                if not near and rnd.random() < .30: tree(x, y, rnd.choice((15, 18, 18, 14, 17)))
                elif m.free(x, y) and rnd.random() < .16:
                    m.put(rl(*rnd.choice(((22, 10), (22, 11), (28, 9), (30, 9), (31, 9), (48, 3), (48, 6)))), x, y)
    m.start = (22, 18)
    return m


# ---------------------------------------------------------------- karakter / efekt atlaslari
def sprites():
    # C++ tarafindaki SpriteId sirasi ile ayni olmali (src/gfx/assets.h)
    names = [td(0, 7),                              # 0 oyuncu (buyucu)
             td(1, 9), td(2, 10), td(3, 10), td(1, 10), td(0, 9),   # 1-5 dusmanlar
             td(7, 9),                              # 6 can iksiri
             rl(34, 9), rl(33, 9), rl(32, 9),       # 7-9 mucevher
             td(0, 10)]                             # 10 yarasa (menu susu)
    im = Image.new('RGBA', (len(names) * T, T))
    for i, t in enumerate(names): im.paste(t, (i * T, 0))
    im.save(f'{OUT}/sprites.png', optimize=True)


def pixel_fx():
    """16x16 hucrelerde efektler: ates topu(4), patlama(6), buz(4), slime mermisi(2), kalp(2), ikon(4)."""
    cells = []
    fire = [(255, 250, 200), (255, 214, 92), (255, 140, 46), (214, 62, 40), (120, 34, 52)]
    ice = [(245, 255, 255), (170, 236, 255), (92, 190, 240), (52, 120, 210), (40, 62, 140)]
    goo = [(230, 255, 220), (140, 240, 150), (70, 200, 130), (34, 130, 100), (24, 70, 66)]

    def disc(pal, r, cx=7.5, cy=7.5, seed=0, wob=.8, hole=0.0, alpha=255):
        im = Image.new('RGBA', (T, T)); rnd = random.Random(seed)
        ph = [rnd.random() * 6.28 for _ in range(3)]
        for y in range(T):
            for x in range(T):
                dx, dy = x - cx, y - cy; d = math.hypot(dx, dy); a = math.atan2(dy, dx)
                R = r + wob * (math.sin(3 * a + ph[0]) + math.sin(5 * a + ph[1])) * .6
                if d <= R and d >= hole * R:
                    k = d / max(R, .1)
                    im.putpixel((x, y), pal[min(4, int(k * 5))] + (alpha,))
        return im
    for i in range(4): cells.append(disc(fire, 4.6, seed=i, wob=1.1))
    for i in range(6): cells.append(disc(fire, 3 + i * 1.0, seed=10 + i, wob=1.4, hole=max(0, (i - 2) * .24), alpha=255 - i * 26))
    for i in range(4): cells.append(disc(ice, 5.4 - i * .9, seed=20 + i, wob=1.5, hole=.0 if i < 2 else .3, alpha=240 - i * 30))
    for i in range(2): cells.append(disc(goo, 3.4 + i * .5, seed=30 + i, wob=.6))
    heart = ["..............", ".XXX....XXX...", "XWWRX..XRRRX..", "XWRRRXXRRRRX..", "XRRRRRRRRRRX..", "XRRRRRRRRRDX..",
             ".XRRRRRRRDX...", "..XRRRRRDX....", "...XRRRDX.....", "....XRDX......", ".....XX......."]
    for full in (1, 0):
        im = Image.new('RGBA', (T, T))
        col = {'X': (58, 32, 52, 255), 'W': (255, 214, 214, 255), 'R': (232, 64, 72, 255), 'D': (176, 40, 64, 255)}
        if not full: col.update(W=(110, 96, 110, 255), R=(88, 74, 92, 255), D=(74, 60, 80, 255))
        for y, row in enumerate(heart):
            for x, c in enumerate(row):
                if c in col: im.putpixel((x + 2, y + 2), col[c])
        cells.append(im)
    # yetenek ikonlari: ates, buz, isinlanma, alev cemberi
    cells.append(disc(fire, 6, seed=3, wob=1.6))
    ic = Image.new('RGBA', (T, T)); d = ImageDraw.Draw(ic)
    for a in range(0, 180, 45):
        c, s = math.cos(math.radians(a)) * 6.5, math.sin(math.radians(a)) * 6.5
        d.line((7.5 - c, 7.5 - s, 7.5 + c, 7.5 + s), fill=(170, 236, 255, 255))
    d.rectangle((6, 6, 9, 9), fill=(245, 255, 255, 255)); cells.append(ic)
    ds = Image.new('RGBA', (T, T)); d = ImageDraw.Draw(ds)
    for i, c in enumerate(((120, 84, 190), (164, 120, 230), (226, 200, 255))):
        d.polygon([(2 + i * 4, 3), (7 + i * 4, 8), (2 + i * 4, 13), (4 + i * 4, 8)], fill=c + (255,))
    cells.append(ds)
    rg = Image.new('RGBA', (T, T))
    for i in range(8):
        a = i * math.pi / 4
        f = disc(fire, 2.0, cx=7.5 + 5 * math.cos(a), cy=7.5 + 5 * math.sin(a), wob=.2); rg.alpha_composite(f)
    cells.append(rg)
    im = Image.new('RGBA', (len(cells) * T, T))
    for i, c in enumerate(cells): im.paste(c, (i * T, 0))
    im.save(f'{OUT}/fx.png', optimize=True); print('fx hucre:', len(cells))


def ui():
    base = f'{SRC}/kenney_ui_parck_adventure/PNG/Double'
    for n in ('panel_brown', 'panel_brown_dark', 'button_brown', 'button_grey', 'button_red', 'panel_border_brown', 'banner_hanging'):
        Image.open(f'{base}/{n}.png').convert('RGBA').save(f'{OUT}/ui/{n}.png', optimize=True)


def fonts():
    """DejaVu Sans Bold'u uc boyda atlasa pisirir -> cihazda SDL2_ttf gerekmez."""
    path = next((p for p in ('/usr/share/fonts/TTF/DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf')
                 if os.path.exists(p)), os.path.join(HERE, '../../benchmark_game/assets/font.ttf'))
    chars = [chr(c) for c in range(32, 127)] + list('çğıöşüÇĞİÖŞÜâ°±²·×–—•…←↑→↓✓▶')
    for size in (16, 22, 40):
        f = ImageFont.truetype(path, size); asc, desc = f.getmetrics()
        W = 512; x = y = 0; rowh = 0; glyphs = []; im = Image.new('L', (W, 2048))
        d = ImageDraw.Draw(im)
        for ch in chars:
            l, t, r, b = d.textbbox((0, 0), ch, font=f); gw, gh = max(0, r - l), max(0, b - t)
            if x + gw + 1 > W: x = 0; y += rowh + 1; rowh = 0
            if gw: d.text((x - l, y - t), ch, font=f, fill=255)
            glyphs.append((ord(ch), x, y, gw, gh, l, t, round(d.textlength(ch, font=f)))); x += gw + 1; rowh = max(rowh, gh)
        im = im.crop((0, 0, W, y + rowh))
        rgba = Image.new('RGBA', im.size, (255, 255, 255, 0)); rgba.putalpha(im); rgba.save(f'{OUT}/ui/font{size}.png', optimize=True)
        with open(f'{OUT}/ui/font{size}.txt', 'w') as o:
            o.write(f'{asc + desc} {len(glyphs)}\n')
            for g in glyphs: o.write(' '.join(map(str, g)) + '\n')


if __name__ == '__main__':
    prev = os.environ.get('ONIZLEME')
    for m in (dungeon(), village(), forest()):
        full = m.save()
        if prev:
            d = ImageDraw.Draw(full, 'RGBA')
            for y in range(m.h):
                for x in range(m.w):
                    if m.solid[y][x]: d.rectangle((x*T+6, y*T+6, x*T+9, y*T+9), fill=(255, 0, 0, 200))
            d.rectangle((m.start[0]*T, m.start[1]*T, m.start[0]*T+15, m.start[1]*T+15), outline=(255, 0, 255))
            full.resize((full.width * 2, full.height * 2), 0).save(f'{prev}/{m.name}.png')
    sprites(); pixel_fx(); ui(); fonts()
