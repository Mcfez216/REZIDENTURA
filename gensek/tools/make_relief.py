#!/usr/bin/env python3
"""make_relief.py - bakes the terrain under GENSEK's political map into images/.

    npm pack three-globe && tar xzf three-globe-*.tgz       (its example images are NASA Blue Marble, public domain)
    python3 tools/make_relief.py package/example/img

Reads earth-topology.png (elevation) and earth-water.png (the sea), both plate carree, and reprojects them into the
game's own Robinson projection (centred on 10 degrees east, 56 S to 84 N; see make_map.py). Writes:

    images/map_base.jpg   the old atlas sheet: tinted relief on the land, shallows and a paper tone on the sea
    images/map_shade.png  light and shadow alone, to lay over the countries' colours (transparent on the sea)
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageFilter

SRC = sys.argv[1] if len(sys.argv) > 1 else "package/example/img"
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "images")
LON0, LAT_MIN, LAT_MAX = 10.0, -56.0, 84.0
W = 3072

RX = [1.0000, 0.9986, 0.9954, 0.9900, 0.9822, 0.9730, 0.9600, 0.9427, 0.9216, 0.8962, 0.8679, 0.8350, 0.7986, 0.7597, 0.7186, 0.6732, 0.6213, 0.5722, 0.5322]
RY = [0.0000, 0.0620, 0.1240, 0.1860, 0.2480, 0.3100, 0.3720, 0.4340, 0.4958, 0.5571, 0.6176, 0.6769, 0.7346, 0.7903, 0.8435, 0.8936, 0.9394, 0.9761, 1.0000]
def rob(lon, lat):
    a = min(abs(lat), 90) / 5.0; i = min(int(a), 17); f = a - i
    X = RX[i] + (RX[i + 1] - RX[i]) * f; Y = RY[i] + (RY[i + 1] - RY[i]) * f
    return 0.8487 * X * math.radians(lon - LON0), -1.3523 * Y * math.copysign(1, lat)
x0, _ = rob(LON0 - 180, 0); x1, _ = rob(LON0 + 181.5, 0)
_, y0 = rob(0, LAT_MAX); _, y1 = rob(0, LAT_MIN)
H_MAP = (y1 - y0) / (x1 - x0)
H = int(round(W * H_MAP))

# the inverse: latitude from the Robinson y by a fine table, then longitude from x at that latitude
lats = np.linspace(-90, 90, 18001)
ys = np.array([rob(0, l)[1] for l in lats])
order = np.argsort(ys)
Xs = np.array([0.8487 * (RX[min(int(abs(l) / 5), 17)] + (RX[min(int(abs(l) / 5), 17) + 1] - RX[min(int(abs(l) / 5), 17)]) * (abs(l) / 5 - min(int(abs(l) / 5), 17))) for l in lats])

v = (np.arange(H) + 0.5) / W           # map units, same scale across and down
u = (np.arange(W) + 0.5) / W
ry = y0 + v * (x1 - x0)
lat = np.interp(ry, ys[order], lats[order])
xs = np.interp(lat, lats, Xs)
rx = x0 + u * (x1 - x0)
LON = LON0 + np.degrees(rx[None, :] / xs[:, None])
LAT = np.repeat(lat[:, None], W, axis=1)

def sample(img, lon, la):
    a = np.asarray(img, dtype=np.float32); h, w = a.shape[:2]
    fx = ((lon + 180) % 360) / 360 * w - 0.5; fy = (90 - la) / 180 * h - 0.5
    ix = np.floor(fx).astype(int); iy = np.clip(np.floor(fy).astype(int), 0, h - 2); tx = fx - ix; ty = np.clip(fy - iy, 0, 1)
    ix0 = ix % w; ix1 = (ix + 1) % w
    return (a[iy, ix0] * (1 - tx) + a[iy, ix1] * tx) * (1 - ty) + (a[iy + 1, ix0] * (1 - tx) + a[iy + 1, ix1] * tx) * ty

elev = sample(Image.open(os.path.join(SRC, "earth-topology.png")).convert("L"), LON, LAT) / 248.0
water = sample(Image.open(os.path.join(SRC, "earth-water.png")).convert("L"), LON, LAT) / 255.0
land = np.clip((0.55 - water) * 6, 0, 1)
land = np.asarray(Image.fromarray((land * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.8)), dtype=np.float32) / 255

# hillshade: light from the north-west, the old cartographers' convention
e = np.asarray(Image.fromarray((elev * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.2)), dtype=np.float32) / 255
gy, gx = np.gradient(e * 34.0)
nx, ny, nz = -gx, -gy, np.ones_like(e)
n = np.sqrt(nx * nx + ny * ny + nz * nz)
L = np.array([-0.55, -0.62, 0.56]); L /= np.linalg.norm(L)
shade = (nx * L[0] + ny * L[1] + nz * L[2]) / n
flat = L[2]
rel = np.clip((shade - flat) * 1.9, -1, 1)          # below 0 shadow, above 0 light

# distance from the coast, for the shallows
from scipy import ndimage
lab, nlab = ndimage.label(land >= 0.5)
sizes = ndimage.sum(np.ones_like(land), lab, range(nlab + 1))
big = (sizes >= 40)[lab] & (lab > 0)                                  # specks of land get no shallows of their own
dist = ndimage.distance_transform_edt(~big) / W * 360                 # rough degrees
shallow = np.exp(-dist / 1.4)
lines = sum(((dist > d - 0.10) & (dist < d + 0.10)).astype(np.float32) * a for d, a in ((0.45, 0.55), (1.1, 0.35), (2.0, 0.2)))
lines = np.asarray(Image.fromarray((np.clip(lines, 0, 1) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(0.6)), dtype=np.float32) / 255

rng = np.random.default_rng(7)
grain = np.asarray(Image.fromarray((rng.random((H, W)) * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(1.0)), dtype=np.float32) / 255 - 0.5
blot = np.asarray(Image.fromarray((rng.random((H // 32 + 1, W // 32 + 1)) * 255).astype(np.uint8)).resize((W, H), Image.BICUBIC), dtype=np.float32) / 255 - 0.5

def mix(a, b, t): return a + (b - a) * t[..., None]
deep = np.array([0x6F, 0x8C, 0x93], np.float32); shal = np.array([0xA9, 0xBF, 0xBB], np.float32)
sea = mix(np.broadcast_to(deep, (H, W, 3)), np.broadcast_to(shal, (H, W, 3)), shallow)
sea = mix(sea, np.broadcast_to(np.array([0x4E, 0x66, 0x6C], np.float32), (H, W, 3)), lines * 0.35)
low = np.array([0xD9, 0xCF, 0xB0], np.float32); high = np.array([0xB5, 0xA2, 0x7E], np.float32); peak = np.array([0xEC, 0xE6, 0xD6], np.float32)
ground = mix(np.broadcast_to(low, (H, W, 3)), np.broadcast_to(high, (H, W, 3)), np.clip(e * 2.2, 0, 1))
ground = mix(ground, np.broadcast_to(peak, (H, W, 3)), np.clip((e - 0.62) * 3, 0, 1))
ground = ground * (1 + rel[..., None] * 0.42)
img = mix(sea, ground, land)
img = img * (1 + grain[..., None] * 0.06 + blot[..., None] * 0.07)
os.makedirs(OUT, exist_ok=True)
Image.fromarray(np.clip(img, 0, 255).astype(np.uint8)).save(os.path.join(OUT, "map_base.jpg"), quality=88)

# the overlay: black for shadow, white for light, strength in alpha, only on land
a = np.abs(rel) * land
a = np.clip(a * 0.62 + np.clip(e - 0.15, 0, 1) * 0.10 * land, 0, 0.75)
rgb = np.where(rel[..., None] < 0, 0, 255).astype(np.uint8).repeat(3, axis=2)
rgba = np.dstack([rgb, (a * 255).astype(np.uint8)])
Image.fromarray(rgba, "RGBA").resize((W // 2 * 3 // 2, int(H * 0.75)), Image.LANCZOS).save(os.path.join(OUT, "map_shade.png"), optimize=True)
print("wrote", W, "x", H, "to", OUT)
