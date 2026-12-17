import sys, numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
B = np.load(sys.argv[1]); F = np.load(sys.argv[2]); out = sys.argv[3]
top, bottom, side, feather = 0.08, 0.065, 62.0, 0.012
ENERGY_FROM, ENERGY_TO, SIGMA = 0.08e-3, 0.16e-3, 0
tpl = B['tpl']; valid = B['valid']; hgt = B['height']; conf = B['conf']
anose = F['anose']
dz = tpl[..., 2] - anose[2]
az = np.degrees(np.arctan2(tpl[..., 0], -(tpl[..., 1] - (anose[1] + 0.09))))
def ramp(x, a, b):
    return np.clip((x - a) / (b - a), 0, 1)
m = ramp(-dz, -top - feather, -top) * ramp(dz, -bottom - feather, -bottom) * ramp(-np.abs(az), -side - 15, -side)
m *= np.clip(conf / 0.5, 0, 1)
m = np.where(valid & np.isfinite(hgt), m, 0)
sigma = SIGMA
h0 = np.where(valid & np.isfinite(hgt), hgt, 0); w = (valid & np.isfinite(hgt)).astype(float)
low = gaussian_filter(h0, sigma) / np.maximum(gaussian_filter(w, sigma), 1e-6) if sigma > 0 else 0
hp = h0 - low
fine = hp - gaussian_filter(hp, 2.0)
energy = np.sqrt(gaussian_filter(fine ** 2, 5.0))
e0, e1 = ENERGY_FROM, ENERGY_TO
m *= np.clip(1 - (energy - e0) / (e1 - e0), 0, 1)
m *= np.clip(1 - (np.abs(hp) - 1.2e-3) / 0.8e-3, 0, 1)
m = gaussian_filter(m, 2.0)
np.save(out, m)
np.save(out.replace('.npy', '_hp.npy'), hp)
hp = hp * m
gy, gx = np.gradient(hp)
shade = np.clip(0.5 + (gx * 0.6 - gy * 0.8) / (0.4 / 2048) * 0.15, 0, 1)
img = (np.stack([shade] * 3, -1) * 255).astype(np.uint8); img[~valid] = (40, 40, 40)
Image.fromarray(img).rotate(90, expand=True).save(out.replace('.npy', '.png'))
print('masked texels', (m > 0.5).sum(), 'hp std mm in mask', hp[m > 0.5].std() * 1000)
