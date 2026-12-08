"""CHUM logo (minimal heavy wordmark + accent bar) and app icon.
Outputs: res/logo.raw (uint32 w, uint32 h, then premultiplied BGRA rows top-down), preview png, res/chum.ico"""
import sys, struct, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter

ICO_IN, RAW_OUT, PREVIEW, ICO_OUT = sys.argv[1:5]
FONT = '/usr/share/fonts/truetype/google-fonts/ofl/archivoblack/ArchivoBlack-Regular.ttf'

# ---------------- fin from the user's icon
src = Image.open(ICO_IN); src.load(); src = src.convert('RGBA')
fin = src.crop((0, 0, src.width, 84)); fin = fin.crop(fin.getbbox())

# ---------------- wordmark: minimal, heavy, upright. One flat colour; CHUM.exe adds the glitch live.
MONT = '/usr/share/fonts/truetype/google-fonts/ofl/montserrat/Montserrat[wght].ttf'
S = 4
font = ImageFont.truetype(MONT, 96 * S)
try: font.set_variation_by_axes([900])
except Exception: pass
probe = Image.new('L', (10, 10)); pd = ImageDraw.Draw(probe)
TRACK = -6 * S                                  # tight tracking
widths = [pd.textlength(ch, font=font) for ch in "CHUM"]
W = int(sum(widths) + TRACK * 3 + 40 * S); H = 120 * S
mask = Image.new('L', (W, H), 0); d = ImageDraw.Draw(mask)
x = 20 * S
for ch, w_ in zip("CHUM", widths):
    d.text((x, 0), ch, font=font, fill=255); x += w_ + TRACK
bb = mask.getbbox()
# a short accent bar under the word: the only ornament
bar_h = 7 * S; gap = 9 * S
mask = mask.crop((bb[0], bb[1], bb[2], bb[3] + gap + bar_h))
W, H = mask.size
m = np.array(mask).astype(np.float32) / 255.0
m[H - bar_h:, :] = 0
acc = np.zeros_like(m); acc[H - bar_h:, : int(W * 0.34)] = 1.0
word = np.array([236, 246, 255], dtype=np.float32); accent = np.array([64, 214, 255], dtype=np.float32)
rgb = word * m[..., None] + accent * acc[..., None]
a = np.clip(m + acc, 0, 1)
img = Image.fromarray(np.dstack([rgb, a * 255]).astype(np.uint8), 'RGBA')
img = img.resize((W // S, H // S), Image.LANCZOS)
pad = Image.new('RGBA', (img.width + 4, img.height + 4), (0, 0, 0, 0)); pad.alpha_composite(img, (2, 2)); img = pad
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
