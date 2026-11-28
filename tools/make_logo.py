"""CHUM logo (chrome keygen wordmark + shark fin) and app icon.
Outputs: res/logo.raw (uint32 w, uint32 h, then premultiplied BGRA rows top-down), preview png, res/chum.ico"""
import sys, struct, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ICO_IN, RAW_OUT, PREVIEW, ICO_OUT = sys.argv[1:5]
FONT = '/usr/share/fonts/truetype/google-fonts/ofl/archivoblack/ArchivoBlack-Regular.ttf'

# ---------------- fin from the user's icon
src = Image.open(ICO_IN); src.load(); src = src.convert('RGBA')
fin = src.crop((0, 0, src.width, 84)); fin = fin.crop(fin.getbbox())

# ---------------- wordmark mask
S = 4  # supersample
W, H = 560 * S, 132 * S
mask = Image.new('L', (W, H), 0)
d = ImageDraw.Draw(mask)
font = ImageFont.truetype(FONT, 112 * S)
tx = 128 * S
d.text((tx, 2 * S), "CHUM", font=font, fill=255)
finm = fin.getchannel('A').resize((int(fin.width * 1.25 * S), int(fin.height * 1.25 * S)), Image.LANCZOS)
mask.paste(finm, (6 * S, 26 * S), finm)
# italic shear
mask = mask.transform(mask.size, Image.AFFINE, (1, 0.16, -14 * S, 0, 1, 0), Image.BICUBIC)
bb = mask.getbbox()
mask = mask.crop((bb[0] - 10 * S, bb[1] - 10 * S, bb[2] + 10 * S, bb[3] + 10 * S))
W, H = mask.size
m = np.array(mask).astype(np.float32) / 255.0

# ---------------- chrome gradient (bright sky, hard horizon, reflective floor)
y = np.linspace(0, 1, H)[:, None]
top = np.array([255, 255, 255]); sky = np.array([150, 210, 255]); hor = np.array([10, 30, 90])
flo = np.array([40, 150, 255]); bot = np.array([220, 245, 255])
def lerp(a, b, t): return a + (b - a) * t
grad = np.zeros((H, 1, 3))
for i, t in enumerate(y[:, 0]):
    if t < 0.48: c = lerp(top, sky, t / 0.48)
    elif t < 0.53: c = lerp(sky, hor, (t - 0.48) / 0.05)
    elif t < 0.60: c = lerp(hor, flo, (t - 0.53) / 0.07)
    else: c = lerp(flo, bot, (t - 0.60) / 0.40)
    grad[i, 0] = c
fill = np.repeat(grad, W, axis=1)

# ---------------- outline + glow
mask_img = Image.fromarray((m * 255).astype(np.uint8))
out1 = np.array(mask_img.filter(ImageFilter.MaxFilter(2 * 3 * S + 1))).astype(np.float32) / 255.0
glow = np.array(mask_img.filter(ImageFilter.MaxFilter(2 * 5 * S + 1)).filter(ImageFilter.GaussianBlur(9 * S))).astype(np.float32) / 255.0

rgb = np.zeros((H, W, 3)); a = np.zeros((H, W))
glow_c = np.array([30, 120, 255])
rgb += glow_c * glow[..., None]; a = np.maximum(a, glow * 0.85)
edge = np.clip(out1 - m, 0, 1)
rgb = rgb * (1 - out1[..., None]) + np.array([2, 8, 30]) * out1[..., None]; a = np.maximum(a, out1)
rgb = rgb * (1 - m[..., None]) + fill * m[..., None]
# thin bright rim on top edges
rim = np.clip(m - np.roll(m, S * 2, axis=0), 0, 1)
rgb += np.array([255, 255, 255]) * rim[..., None] * 0.6

# (no baked glitch: CHUM.exe glitches the logo live)
rgb = np.clip(rgb, 0, 255); a = np.clip(a, 0, 1)
img = Image.fromarray(np.dstack([rgb, a * 255]).astype(np.uint8), 'RGBA')
img = img.resize((W // S, H // S), Image.LANCZOS)
w, h = img.size
bg = Image.new('RGBA', img.size, (0, 3, 12, 255)); bg.alpha_composite(img); bg.save(PREVIEW)

arr = np.array(img).astype(np.float32)
al = arr[..., 3:4] / 255.0
pm = np.concatenate([arr[..., :3] * al, arr[..., 3:4]], axis=2).astype(np.uint8)
bgra = pm[..., [2, 1, 0, 3]]
with open(RAW_OUT, 'wb') as f:
    f.write(struct.pack('<II', w, h)); f.write(bgra.tobytes())
print('logo', w, h)

# ---------------- icon: user's fin + bold "CHUM" in the same black style
ic = Image.new('RGBA', (256, 256), (0, 0, 0, 0))
fi = fin.resize((int(fin.width * 2.3), int(fin.height * 2.3)), Image.LANCZOS)
ic.alpha_composite(fi, ((256 - fi.width) // 2, 18))
dd = ImageDraw.Draw(ic)
f2 = ImageFont.truetype(FONT, 74)
tw = dd.textlength("CHUM", font=f2)
dd.text(((256 - tw) / 2, 140), "CHUM", font=f2, fill=(0, 0, 0, 255))
ic.save(ICO_OUT, sizes=[(256, 256), (128, 128), (64, 64), (48, 48), (32, 32), (24, 24), (16, 16)])
ic.save(PREVIEW.replace('.png', '_icon.png'))
print('icon ok')
