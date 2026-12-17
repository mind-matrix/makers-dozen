import sys, numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter, zoom
Image.MAX_IMAGE_PIXELS = None
tex_path, cheek_path, out = sys.argv[1:4]
N = 96
OUT = 256
tex = Image.open(tex_path).convert('RGB'); W, H = tex.size
u, v = np.load(cheek_path)[0]
cx, cy = int(u * W), int((1 - v) * H)
patch = np.asarray(tex.crop((cx - 96 + 4, cy + 4, cx - 96 + 4 + N, cy + 4 + N))).astype(float) / 255
lum = (patch ** 2.2) @ np.array([0.2126, 0.7152, 0.0722])
detail = np.log(lum) - np.log(gaussian_filter(lum, 2.0, mode='wrap'))
detail -= detail.mean()
# make it tile: blend with a half-shifted copy under a window that hides each copy's seams
x = (np.arange(N) + 0.5) / N
w1 = np.outer(np.sin(np.pi * x) ** 2, np.sin(np.pi * x) ** 2)
w2 = np.roll(np.roll(w1, N // 2, 0), N // 2, 1)
shifted = np.roll(np.roll(detail, N // 2, 0), N // 2, 1)
tile = (w1 * detail + w2 * shifted) / (w1 + w2)
tile = zoom(np.tile(tile, (3, 3)), OUT / N, order=3)[OUT:2 * OUT, OUT:2 * OUT]
tile = (tile - tile.mean()) / tile.std()
q = np.clip(np.round(32768 + tile / 4 * 32767), 0, 65535).astype(np.uint16)
Image.fromarray(q).save(out)
print('tile metres', N * float(sys.argv[4]) / 1000, 'clipped', (np.abs(tile) > 4).sum())
