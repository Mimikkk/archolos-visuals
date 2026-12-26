"""Paints what a surface looks like from close by, where the pictures of the game have nothing more to show. python detail.py <folder with
numpy and PIL> -> detail0..3.dxt: stone, soil, wood, plaster and cloth. They repeat without a seam. Red and green: slope, blue: height,
alpha: brighter and darker places, 128 = as it is"""
import sys
if len(sys.argv) > 1: sys.path.insert(0, sys.argv[1])
import numpy as np
from PIL import Image
from grass import dxt5

N = 512
rng = np.random.default_rng(5)
fy, fx = np.meshgrid(np.fft.fftfreq(N) * N, np.fft.fftfreq(N) * N, indexing='ij')
fr = np.hypot(fx, fy); fr[0, 0] = 1

def noise(low, high, fall=1.0, stretch=1.0):
    """noise made of waves between two sizes: repeats by itself. stretch: longer along one side"""
    f = np.hypot(fx, fy * stretch); f[0, 0] = 1
    band = np.exp(-(np.log(f / low).clip(None, 0) * 2.2) ** 2) * np.exp(-(np.log(f / high).clip(0) * 2.2) ** 2) / f ** fall
    band[0, 0] = 0
    a = np.fft.ifft2(np.fft.fft2(rng.standard_normal((N, N))) * band).real
    return a / a.std()

def fibres(low, high, long):
    """lines that run from left to right. long: how many ends there are on the way"""
    f = np.abs(fy) + 1e-6
    band = np.exp(-(np.log(f / low).clip(None, 0) * 2) ** 2) * np.exp(-(np.log(f / high).clip(0) * 2) ** 2) / f ** .4 * np.exp(-(fx / long) ** 2); band[0] = 0
    a = np.fft.ifft2(np.fft.fft2(rng.standard_normal((N, N))) * band).real
    return a / a.std()

def spots(count, small, large, deep=1.0):
    """pits or pebbles, round the edges"""
    y, x = np.mgrid[0:N, 0:N]; out = np.zeros((N, N))
    for _ in range(count):
        r = small + (large - small) * rng.random() ** 2.5; cx, cy = rng.random(2) * N; k = .7 + .6 * rng.random()
        R = int(r * 1.8) + 2; ys, xs = np.arange(int(cy) - R, int(cy) + R), np.arange(int(cx) - R, int(cx) + R)
        d = np.hypot((xs[None] - cx) / k, (ys[:, None] - cy) * k) / r
        ix = np.ix_(ys % N, xs % N); out[ix] = np.maximum(out[ix], np.sqrt(np.clip(1 - d * d, 0, 1)) * r / large * deep)
    return out

def save(name, h, albedo, steep):
    gx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * steep; gy = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * steep
    l = np.sqrt(gx * gx + gy * gy + 1); hh = (h - h.min()) / (h.max() - h.min())
    a = np.dstack([.5 - gx / l * .5, .5 - gy / l * .5, hh, np.clip(.5 + albedo * .16, 0, 1)]) * 255
    Image.fromarray(np.dstack([a[..., 3]] * 3 + [np.full((N, N), 255)]).astype(np.uint8)[..., :3]).save(name + '.png')
    levels = [a]
    while levels[-1].shape[0] > 8: p = levels[-1]; levels.append((p[::2, ::2] + p[1::2, ::2] + p[::2, 1::2] + p[1::2, 1::2]) / 4)
    with open(name + '.dxt', 'wb') as f:
        f.write(np.array([N, N, len(levels)], '<u4').tobytes())
        for l in levels: f.write(dxt5(l))
    print(name)

# stone: grain, pits, a few cracks
crack = np.exp(-(np.abs(noise(3, 14, 1.2)) * 9) ** 1.2); pits = spots(260, 2, 9)
h = noise(8, 160, 1.0) * .55 + noise(60, 250, .3) * .35 - crack * 1.5 - pits * 1.1
save('detail0', h, noise(4, 90, .9) * .75 + noise(90, 250, 0) * .55 - crack * 1.3 - pits * .9, .55)
# soil: crumbs and small stones
peb = spots(900, 2, 13); h = noise(20, 250, .7) * .5 + peb * 2.6
save('detail1', h, noise(5, 60, .9) * .7 + noise(80, 250, 0) * .6 + peb * 1.0 - (peb == 0) * .35, .50)
# wood: fibres
f1, f2 = fibres(8, 60, 7), fibres(50, 200, 14); h = f1 * .6 + f2 * .35
save('detail2', h, f1 * .75 + f2 * .45 + noise(3, 30, 1) * .35, .38)
# plaster and cloth: fine and even
h = noise(30, 250, .5) * .5 + noise(5, 30, 1) * .4
save('detail3', h, noise(4, 60, 1) * .55 + noise(100, 250, 0) * .45, .32)
