"""Build CHUM's 'marbled / corrupted' keyboard map from the X98 manual line-art.
Inputs : art/kb_full.png (1200 dpi render of the manual's top-view drawing)
Outputs: res/kbart.bmp (8-bit paletted, loaded by the GUI) and src/kbart_map.h (key hotspots -> HID usage)."""
import sys, numpy as np
from PIL import Image, ImageFilter
from scipy import ndimage

SRC, OUT_BMP, OUT_H, PREVIEW = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
OUT_W = 880
rng = np.random.default_rng(1337)

L = np.array(Image.open(SRC).convert('L')).astype(np.float32)
# erase the manual's numbered call-out bubble ("5") that overlaps the top-left of the case
L[0:68, 0:320] = 255
L[80:118, 170:245] = 255

# ---- keycap detection (white connected regions of key-face size)
white = L > 200
lab, n = ndimage.label(white)
caps = []
for i, sl in enumerate(ndimage.find_objects(lab)):
    h = sl[0].stop - sl[0].start; w = sl[1].stop - sl[1].start
    if 40 < h < 200 and 40 < w < 900 and (lab[sl] == i + 1).sum() > 0.55 * h * w:
        caps.append([sl[1].start, sl[0].start, w, h])
caps.sort(key=lambda c: (c[1], c[0]))
rows = []
for c in caps:
    cy = c[1] + (c[3] if c[3] < 120 else 80) / 2
    for r in rows:
        if abs(r['cy'] - cy) < 40: r['k'].append(c); break
    else: rows.append({'cy': cy, 'k': [c]})
for r in rows: r['k'].sort(key=lambda c: c[0])
counts = [len(r['k']) for r in rows]
assert counts == [18, 19, 19, 17, 17, 12], counts

FN = 0xF0  # marker for the Fn key (matrix action 0A 01 00 00)
LAYOUT = [
    [0x29,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,0x40,0x41,0x42,0x43,0x44,0x45,0x4C,0x49,0x46,0x47,0x48],
    [0x35,0x1E,0x1F,0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x2D,0x2E,0x2A,0x4A,0x53,0x54,0x55,0x56],
    [0x2B,0x14,0x1A,0x08,0x15,0x17,0x1C,0x18,0x0C,0x12,0x13,0x2F,0x30,0x31,0x4B,0x5F,0x60,0x61,0x57],
    [0x39,0x04,0x16,0x07,0x09,0x0A,0x0B,0x0D,0x0E,0x0F,0x33,0x34,0x28,0x4E,0x5C,0x5D,0x5E],
    [0xE1,0x1D,0x1B,0x06,0x19,0x05,0x11,0x10,0x36,0x37,0x38,0xE5,0x52,0x59,0x5A,0x5B,0x58],
    [0xE0,0xE3,0xE2,0x2C,0xE6,FN,0xE4,0x50,0x51,0x4F,0x62,0x63],
]

# ---- crop: union of keycaps + margin for the case outline
kx0 = min(c[0] for c in caps); ky0 = min(c[1] for c in caps)
kx1 = max(c[0] + c[2] for c in caps); ky1 = max(c[1] + c[3] for c in caps)
M = 70
y0, y1, x0, x1 = max(0, ky0 - M), min(L.shape[0], ky1 + M), max(0, kx0 - M), min(L.shape[1], kx1 + M)
L = L[y0:y1, x0:x1].copy()
for r in rows:
    for c in r['k']: c[0] -= x0; c[1] -= y0
# remove manual call-out bubbles that intrude above the top row: blank everything above the case top edge
H0, W0 = L.shape
# ---- scale
s = OUT_W / W0
OUT_H_PX = int(round(H0 * s))
# thicken strokes before the 2.7x downscale so labels survive (min filter = grow dark ink)
L_thick = np.array(Image.fromarray(L.astype(np.uint8)).filter(ImageFilter.MinFilter(5))).astype(np.float32)
# key-face mask (inside the caps) to calm the marble behind the legends
face = np.zeros_like(L, dtype=np.uint8)
for r in rows:
    for c in r['k']: face[c[1] + 6:c[1] + c[3] - 6, c[0] + 6:c[0] + c[2] - 6] = 255
lines = 1.0 - L_thick / 255.0
lines_img = Image.fromarray((lines * 255).astype(np.uint8)).resize((OUT_W, OUT_H_PX), Image.LANCZOS)
ln = np.array(lines_img).astype(np.float32) / 255.0
ln = np.clip(ln * 1.5, 0, 1)
H, W = ln.shape
facem = np.array(Image.fromarray(face).resize((W, H), Image.BILINEAR)).astype(np.float32) / 255.0

# ---- marble: domain-warped sine veins over multi-octave value noise
def value_noise(h, w, cell):
    gh, gw = h // cell + 2, w // cell + 2
    g = rng.random((gh, gw)).astype(np.float32)
    img = Image.fromarray((g * 255).astype(np.uint8)).resize((gw * cell, gh * cell), Image.BICUBIC)
    return np.array(img).astype(np.float32)[:h, :w] / 255.0
turb = sum(value_noise(H, W, c) / (i + 1) for i, c in enumerate([96, 48, 24, 12, 6]))
turb /= turb.max()
yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
veins = np.sin(xx * 0.018 + yy * 0.007 + turb * 11.0)
veins = 1.0 - np.abs(veins) ** 0.35           # thin bright veins
marble = 0.55 * turb + 0.45 * veins

deep = np.array([4, 10, 26], np.float32); mid = np.array([18, 58, 120], np.float32)
vein = np.array([70, 150, 255], np.float32); ice = np.array([200, 236, 255], np.float32)
m = marble[..., None]
img = deep + (mid - deep) * np.clip(m * 1.25, 0, 1) + (vein - mid) * np.clip((m - 0.58) * 2.4, 0, 1) * 0.8
img = img * (1 - 0.55 * facem[..., None]) + np.array([3, 9, 22], np.float32) * 0.55 * facem[..., None]   # darker key faces

# ---- glowing line-art
glow = np.array(Image.fromarray((ln * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(2.4))).astype(np.float32) / 255.0
img = img * (1 - 0.5 * ln[..., None])
img += np.array([30, 120, 255], np.float32) * (glow[..., None] * 0.9)
img += (ice - img) * np.clip(ln[..., None] * 1.3, 0, 1)

# ---- light corruption only: three thin band shifts, 1px chroma fringe, faint scanlines
img = np.clip(img, 0, 255)
for _ in range(3):
    y = int(rng.integers(0, H - 8)); h = int(rng.integers(1, 3)); dx = int(rng.integers(-5, 6))
    img[y:y + h] = np.roll(img[y:y + h], dx, axis=1)
b_ = np.roll(img[..., 2], -1, axis=1); img[..., 2] = np.maximum(b_, img[..., 2] * 0.85)
img[::2] *= 0.93
sp = rng.random((H, W)) < 0.0006
img[sp] = [140, 220, 255]
img = np.clip(img, 0, 255).astype(np.uint8)

out = Image.fromarray(img, 'RGB')
out.save(PREVIEW)
out.quantize(colors=256, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE).save(OUT_BMP)

# ---- hotspot table
lines_h = ['/* Generated by tools/make_art.py: key hotspots on res/kbart.bmp (%dx%d). hid 0xF0 = Fn */' % (W, H),
           '#define KBART_W %d' % W, '#define KBART_H %d' % H,
           'typedef struct { int16_t x, y, w, h; uint8_t hid; } kb_hot;',
           'static const kb_hot KBART_HOT[] = {']
total = 0
for r, codes in zip(rows, LAYOUT):
    assert len(r['k']) == len(codes)
    for c, code in zip(r['k'], codes):
        x, y, w, h = [int(round(v * s)) for v in c]
        lines_h.append('    { %d, %d, %d, %d, 0x%02X },' % (x - 2, y - 2, w + 4, h + 4, code)); total += 1
lines_h.append('};')
lines_h.append('#define KBART_NHOT %d' % total)
open(OUT_H, 'w').write('\n'.join(lines_h) + '\n')
print('art', W, 'x', H, 'hotspots', total)
