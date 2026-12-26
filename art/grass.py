"""Paints the tufts of grass. python grass.py <folder with PIL and numpy> -> grass.png to look at and grass.dxt (width, height, levels,
then all levels as DXT5), which the build puts into the DLL. Eight pictures: meadow, high meadow, forest
floor, dry, and below them fern, broad leaves, flowers, nettles"""
import sys
if len(sys.argv) > 1: sys.path.insert(0, sys.argv[1])
import numpy as np
from PIL import Image, ImageDraw

rng = np.random.default_rng(11)
W, H, S = 1024, 512, 4   # eight pictures of 256 x 256, painted four times as large

def blade(d, x, high, lean, bend, wide, color, y0=1.0):
    """a blade: a curve that gets thinner. Lighter to the tip and along one side"""
    n = 14; t = np.linspace(0, 1, n + 1)
    cx = x + lean * t + bend * t * t; cy = y0 - high * t * (1 - 0.18 * abs(bend) * t)
    dx, dy = np.gradient(cx), np.gradient(cy); l = np.hypot(dx, dy) + 1e-9; nx, ny = -dy / l, dx / l
    w = wide * (1 - t ** 1.7) + 0.0012
    for i in range(n):
        for side in (-1, 1):
            shade = (0.42 + 0.75 * t[i]) * (1.12 if side > 0 else 0.86)
            c = tuple(int(np.clip(v * shade, 0, 255)) for v in color)
            p = [(cx[i], cy[i]), (cx[i] + side * nx[i] * w[i], cy[i] + side * ny[i] * w[i]), (cx[i + 1] + side * nx[i + 1] * w[i + 1], cy[i + 1] + side * ny[i + 1] * w[i + 1]), (cx[i + 1], cy[i + 1])]
            d.polygon([(a * 256 * S, b * 256 * S) for a, b in p], fill=c + (255,))
    return cx, cy

def leaf(d, x, y, long, wide, turn, color):
    t = np.linspace(0, 1, 9); w = wide * np.sin(np.pi * t ** 0.8)
    c, s = np.cos(turn), np.sin(turn); a = [(x + c * long * u - s * v, y - s * long * u - c * v) for u, v in list(zip(t, w)) + list(zip(t[::-1], -w[::-1]))]
    d.polygon([(p * 256 * S, q * 256 * S) for p, q in a], fill=tuple(int(np.clip(v, 0, 255)) for v in color) + (255,))

def tuft(kind):
    im = Image.new('RGBA', (256 * S, 256 * S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); r = rng.random
    green = np.array([[112, 128, 62], [120, 132, 66], [96, 108, 58], [150, 134, 80]][kind], float)
    count, tall, wide = [(64, .62, .0085), (58, .90, .0080), (30, .46, .0095), (46, .80, .0062)][kind]
    for i in range(count):
        # the ones behind first: darker
        back = i / count; x = .5 + (r() - .5) * .62 * (1 - .25 * r()); out = (x - .5)
        color = green * (0.62 + 0.45 * back) * (0.85 + 0.3 * r()) + np.array([22, 8, 0]) * (r() - .35)
        blade(d, x, tall * (0.45 + 0.55 * r()), out * .35 + (r() - .5) * .10, out * .75 + (r() - .5) * .34, wide * (0.7 + 0.6 * r()), color)
    if kind == 1:   # ears of wild grass
        for _ in range(7):
            x = .5 + (r() - .5) * .5; cx, cy = blade(d, x, .80 + .16 * r(), (r() - .5) * .16, (x - .5) * .4, .0035, (150, 140, 92))
            for k in range(9): leaf(d, cx[-1] - (cx[-1] - cx[-4]) * k / 5, cy[-1] + (cy[-4] - cy[-1]) * k / 5, .032, .006, np.pi / 2 + (1 if k % 2 else -1) * .5, (168, 150, 98))
    if kind == 2:   # a small fern and leaves of clover
        for _ in range(5):
            x = .5 + (r() - .5) * .3; cx, cy = blade(d, x, .30 + .30 * r(), (r() - .5) * .5, (r() - .5) * .5, .004, (84, 94, 46))
            for k in range(2, 14):
                for side in (-1, 1): leaf(d, cx[k], cy[k], .085 * (1 - k / 16), .011, (np.pi / 2 + side * 1.15), np.array([88, 106, 50]) * (.7 + .035 * k + .1 * side))
    if kind == 0:   # clover and a few tiny flowers
        for _ in range(9):
            x = .5 + (r() - .5) * .6; cx, cy = blade(d, x, .16 + .16 * r(), (r() - .5) * .1, 0, .0035, (100, 118, 56))
            for k in range(3): leaf(d, cx[-1], cy[-1], .036, .013, k * 2.09 + r(), np.array([104, 126, 60]) * (.8 + .3 * r()))
    return im.resize((256, 256), Image.BOX)

def plant(kind):
    """what stands between the grass"""
    im = Image.new('RGBA', (256 * S, 256 * S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); r = rng.random
    if kind == 0:   # fern: fronds in a circle, each with leaves that get shorter
        for i in range(11):
            out = -1 + 2 * (i * 7 % 11) / 10; back = .60 + .5 * i / 11
            cx, cy = blade(d, .5 + out * .03, .62 + .26 * r() - .18 * abs(out), out * .24, out * .30 + (r() - .5) * .1, .0045, np.array([92, 98, 50]) * back)
            for k in range(1, 15):
                turn = np.arctan2(cy[k - 1] - cy[k], cx[k] - cx[k - 1]); long = .125 * np.sin(np.pi * min(1, (k + 2) / 16.5)) ** .8
                for side in (-1, 1): leaf(d, cx[k], cy[k], long, .0135, turn + side * 1.12, np.array([84, 112, 48]) * back * (.72 + .035 * k + .10 * side))
    if kind == 1:   # broad leaves close to the ground
        for i in range(15):
            out = -1 + 2 * (i * 4 % 15) / 14; back = .58 + .5 * i / 15; turn = np.pi / 2 - out * 1.05 + (r() - .5) * .3; long = .26 + .20 * r(); wide = .055 + .03 * r(); c = np.array([92, 118, 52]) * back
            x0, y0 = .5 + out * .06, 1 - .02 * r(); cs, sn = np.cos(turn), np.sin(turn)
            leaf(d, x0 + cs * .05, y0 - sn * .05, long, wide, turn, c); leaf(d, x0 + cs * .07, y0 - sn * .07, long * .92, wide * .52, turn + .035, c * 1.16)
            blade(d, x0, sn * (long + .02), cs * (long + .02), 0, .004, c * 1.35, y0)
    if kind == 2:   # flowers of the meadow: white ones and yellow ones
        for i in range(26): blade(d, .5 + (r() - .5) * .5, .22 + .28 * r(), (r() - .5) * .22, (r() - .5) * .3, .0065, np.array([104, 122, 58]) * (.6 + .5 * i / 26))
        for i in range(12):
            cx, cy = blade(d, .5 + (r() - .5) * .52, .42 + .34 * r(), (r() - .5) * .2, (r() - .5) * .16, .003, (108, 124, 60)); x, y = cx[-1], cy[-1]; white = i % 3 != 0; size = .030 if white else .022
            for k in range(9): leaf(d, x, y, size, .008, k * .698 + r() * .3, np.array([226, 224, 208] if white else [214, 178, 44]) * (.85 + .15 * r()))
            for k in range(6): leaf(d, x, y, .011, .006, k * 1.05, (196, 150, 40) if white else (176, 128, 30))
    if kind == 3:   # nettles and high herbs: upright, leaves in pairs
        for i in range(9):
            back = .56 + .5 * i / 9; cx, cy = blade(d, .5 + (i * 5 % 9 - 4) * .058, .62 + .32 * r(), (r() - .5) * .14, (r() - .5) * .14, .0055, np.array([88, 98, 50]) * back)
            for k in range(3, 15):
                long = .095 * (1.15 - k / 17)
                for side in (-1, 1): leaf(d, cx[k], cy[k], long, .021 * (1.1 - k / 20), np.pi / 2 + side * (1.35 - .03 * k) + (r() - .5) * .2, np.array([82, 112, 50]) * back * (.70 + .035 * k + .1 * side))
            for k in range(10): leaf(d, cx[-1], cy[-1] + .012 * k, .018, .006, np.pi / 2 + (1 if k % 2 else -1) * .9, np.array([128, 120, 86]) * back)
    return im.resize((256, 256), Image.BOX)

def bleed(a):
    """colors run out into the empty pixels, or the edges would get dark seams"""
    c = a[..., :3] * (a[..., 3:4] > 0.02); w = (a[..., 3] > 0.02).astype(float)
    for _ in range(40):
        s = sum(np.roll(np.roll(c * w[..., None], i, 0), j, 1) for i in (-1, 0, 1) for j in (-1, 0, 1)); n = sum(np.roll(np.roll(w, i, 0), j, 1) for i in (-1, 0, 1) for j in (-1, 0, 1))
        new = (w == 0) & (n > 0); c[new] = s[new] / n[new][:, None]; w[new] = 1
    c[w == 0] = a[..., :3][a[..., 3] > .5].mean(0)
    return np.dstack([c, a[..., 3]])

def dxt5(im):
    h, w = im.shape[:2]; b = im.reshape(h // 4, 4, w // 4, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 4).astype(float)
    a = b[..., 3]; a0, a1 = np.ceil(a.max(1)), np.floor(a.min(1)); a0 = np.where(a0 == a1, np.minimum(a1 + 1, 255), a0); a1 = np.where(a0 == a1, a0 - 1, a1)
    k = np.stack([a0, a1] + [((7 - i) * a0 + i * a1) / 7 for i in range(1, 7)], 1); ai = np.abs(a[:, :, None] - k[:, None]).argmin(2).astype(np.uint64)
    abits = (ai << (np.arange(16, dtype=np.uint64) * 3)).sum(1)
    rgb = b[..., :3]; wt = b[..., 3:4] / 255 + .02; mean = (rgb * wt).sum(1, keepdims=True) / wt.sum(1, keepdims=True); d = (rgb - mean) * np.sqrt(wt)
    axis = np.linalg.eigh(np.einsum('nki,nkj->nij', d, d) + np.eye(3) * 1e-6)[1][:, :, 2]; t = np.einsum('nki,ni->nk', rgb - mean, axis)
    lo, hi = t.min(1), t.max(1)
    def pack(c): c = np.clip(c, 0, 255); q = np.round(c * [31 / 255, 63 / 255, 31 / 255]).astype(np.int64); return q[:, 0] << 11 | q[:, 1] << 5 | q[:, 2], q * [255 / 31, 255 / 63, 255 / 31]
    c0, e0 = pack(mean[:, 0] + axis * hi[:, None]); c1, e1 = pack(mean[:, 0] + axis * lo[:, None]); s = c0 < c1
    c0, c1 = np.where(s, c1, c0), np.where(s, c0, c1); e0, e1 = np.where(s[:, None], e1, e0), np.where(s[:, None], e0, e1)
    p = np.stack([e0, e1, (2 * e0 + e1) / 3, (e0 + 2 * e1) / 3], 1); ix = ((rgb[:, :, None] - p[:, None]) ** 2).sum(3).argmin(2).astype(np.uint64)
    out = np.zeros(len(b), [('a0', 'u1'), ('a1', 'u1'), ('ab', 'u1', 6), ('c0', '<u2'), ('c1', '<u2'), ('i', '<u4')])
    out['a0'], out['a1'] = a0, a1; out['ab'] = (abits[:, None] >> (np.arange(6, dtype=np.uint64) * 8)) & 255; out['c0'], out['c1'] = c0, c1
    out['i'] = (ix << (np.arange(16, dtype=np.uint64) * 2)).sum(1); return out.tobytes()

if __name__ == '__main__':
    rows = [np.concatenate([bleed(np.asarray(what(k)).astype(float) / 255) for k in range(4)], 1) for what in (tuft, plant)]
    for r in rows: r[-1, :, 3] = 0; r[:2, :, 3] = 0
    a = np.concatenate(rows, 0)
    Image.fromarray((np.clip(a, 0, 1) * 255).astype(np.uint8), 'RGBA').save('grass.png', optimize=True)
    levels = [a * 255]
    while min(levels[-1].shape[:2]) > 8:
        p = levels[-1]; al = p[..., 3:4] + 1e-3; q = np.concatenate([p[..., :3] * al, al], 2); q = (q[::2, ::2] + q[1::2, ::2] + q[::2, 1::2] + q[1::2, 1::2]) / 4
        levels.append(np.concatenate([q[..., :3] / q[..., 3:4], q[..., 3:4]], 2))
    # thin blades get lost in small pictures: as much is covered there as in the large one
    want = (levels[0][..., 3] > 127).mean()
    for l in levels[1:]:
        f = min((abs(((l[..., 3] * g) > 127).mean() - want), g) for g in np.linspace(1, 4, 61))[1]; l[..., 3] = np.clip(l[..., 3] * f, 0, 255)
    with open('grass.dxt', 'wb') as f:
        f.write(np.array([W, H, len(levels)], '<u4').tobytes())
        for l in levels: f.write(dxt5(l))
    print('ok', len(levels))
