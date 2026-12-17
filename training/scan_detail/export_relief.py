import sys, numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter
B = np.load(sys.argv[1]); mask = np.load(sys.argv[2]); hp = np.load(sys.argv[3]); out = sys.argv[4]
RANGE_UV = 0.002
SIZE = 2048
U0, U1, V0, V1, PX = B['U']
tpl = B['tpl']; valid = B['valid']
gy = np.linalg.norm(np.gradient(tpl, axis=0), axis=2); gx = np.linalg.norm(np.gradient(tpl, axis=1), axis=2)
m_per_px = np.nanmedian(np.stack([gx, gy]), axis=0)
ok = np.isfinite(m_per_px) & (m_per_px > 0)
mp = np.where(ok, m_per_px, 0); wt = ok.astype(float)
m_per_px_s = gaussian_filter(mp, 4) / np.maximum(gaussian_filter(wt, 4), 1e-9)
m_per_uv = m_per_px_s * PX
h = np.nan_to_num(hp * mask) / np.maximum(m_per_uv, 1e-6)
print('face m/uv median (template)', np.median(m_per_uv[mask > 0.5]))
full = np.zeros((SIZE, SIZE))
x0 = int(round(U0 * SIZE)); y0 = int(round((1 - V1) * SIZE))
full[y0:y0 + h.shape[0], x0:x0 + h.shape[1]] = h[:SIZE - y0, :SIZE - x0]
q = np.clip(np.round(32768 + full / RANGE_UV * 32767), 0, 65535).astype(np.uint16)
Image.fromarray(q).save(out)
print('saved', out, 'max uv', np.abs(full).max(), 'clipped', (np.abs(full) > RANGE_UV).sum())
