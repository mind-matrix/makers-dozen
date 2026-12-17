import sys, numpy as np
import anny_file
from scipy.spatial import cKDTree
fit_path, anny_path, out_path = sys.argv[1:4]
PX_PER_UV = 2048
U0, U1, V0, V1 = 0.63, 1.0, 0.12, 0.86
F = np.load(fit_path)
fitted, skin, sv, sn = F['fitted'], F['skin'], F['sv'].astype(np.float64), F['sn'].astype(np.float64)
h, a = anny_file.load(anny_path)
uv = a['textureCoordinates'].astype(np.float64); ft = a['faceTextureCoordinates']; af = a['faces']
tri = np.where(skin[af].all(1) & ((uv[ft][:, :, 0] > U0) & (uv[ft][:, :, 1] > V0) & (uv[ft][:, :, 1] < V1)).all(1))[0]
W = int(round((U1 - U0) * PX_PER_UV)); H = int(round((V1 - V0) * PX_PER_UV))
def vnormals(p):
    e1 = p[af[:, 1]] - p[af[:, 0]]; e2 = p[af[:, 2]] - p[af[:, 0]]; fnn = np.cross(e1, e2)
    nn = np.zeros_like(p)
    for c in range(3):
        np.add.at(nn, af[:, c], fnn)
    return nn / (np.linalg.norm(nn, axis=1, keepdims=True) + 1e-12)
vn = vnormals(fitted)
pos = np.full((H, W, 3), np.nan); nor = np.zeros((H, W, 3)); tpl = np.full((H, W, 3), np.nan)
tv = a['templateVertices'].astype(np.float64)
for t in tri:
    P = uv[ft[t]]; X = (P[:, 0] - U0) * PX_PER_UV - 0.5; Y = (V1 - P[:, 1]) * PX_PER_UV - 0.5
    x0, x1 = int(np.floor(X.min())), int(np.ceil(X.max())); y0, y1 = int(np.floor(Y.min())), int(np.ceil(Y.max()))
    x0, y0 = max(x0, 0), max(y0, 0); x1, y1 = min(x1, W - 1), min(y1, H - 1)
    if x1 < x0 or y1 < y0: continue
    gx, gy = np.meshgrid(np.arange(x0, x1 + 1), np.arange(y0, y1 + 1))
    den = (Y[1] - Y[2]) * (X[0] - X[2]) + (X[2] - X[1]) * (Y[0] - Y[2])
    if abs(den) < 1e-12: continue
    l0 = ((Y[1] - Y[2]) * (gx - X[2]) + (X[2] - X[1]) * (gy - Y[2])) / den
    l1 = ((Y[2] - Y[0]) * (gx - X[2]) + (X[0] - X[2]) * (gy - Y[2])) / den
    l2 = 1 - l0 - l1
    m = (l0 >= -1e-4) & (l1 >= -1e-4) & (l2 >= -1e-4)
    if not m.any(): continue
    L = np.stack([l0[m], l1[m], l2[m]], 1)
    vi = af[t]
    pos[gy[m], gx[m]] = L @ fitted[vi]; tpl[gy[m], gx[m]] = L @ tv[vi]
    nn = L @ vn[vi]; nor[gy[m], gx[m]] = nn / np.linalg.norm(nn, axis=1, keepdims=True)
valid = ~np.isnan(pos[..., 0])
print('texels', valid.sum(), 'of', W * H)
from scipy.sparse import coo_matrix, diags
sfv = F['sfv']
ed = np.concatenate([sfv[:, [0, 1]], sfv[:, [1, 2]], sfv[:, [2, 0]]])
ns = len(sv)
Adj = coo_matrix((np.ones(len(ed) * 2), (np.r_[ed[:, 0], ed[:, 1]], np.r_[ed[:, 1], ed[:, 0]])), shape=(ns, ns)).tocsr()
Adj.data[:] = 1.0
Ws = diags(1.0 / np.maximum(np.asarray(Adj.sum(1)).ravel(), 1)) @ Adj
SMOOTH_ITERATIONS = 70
sm = sv.copy()
for _ in range(SMOOTH_ITERATIONS):
    sm = 0.5 * sm + 0.5 * (Ws @ sm)
detail = ((sv - sm) * sn).sum(1)
print('scan detail std mm', detail.std() * 1000)
tree = cKDTree(sv)
P = pos[valid]; N = nor[valid]
K = 8
dist, idx = tree.query(P, k=K, distance_upper_bound=0.015)
good = np.isfinite(dist)
idxc = np.where(good, idx, 0)
Q = sv[idxc]
off = ((Q - P[:, None, :]) * N[:, None, :]).sum(2)
lat = np.linalg.norm((Q - P[:, None, :]) - off[..., None] * N[:, None, :], axis=2)
wt = np.where(good, np.exp(-(lat / 0.0006) ** 2) * np.clip((sn[idxc] * N[:, None, :]).sum(2), 0, 1), 0)
hval = (detail[idxc] * wt).sum(1) / np.maximum(wt.sum(1), 1e-9)
conf = wt.sum(1)
height = np.full((H, W), np.nan); height[valid] = hval
confm = np.zeros((H, W)); confm[valid] = conf
np.savez(out_path, height=height, conf=confm, tpl=tpl, valid=valid, U=np.array([U0, U1, V0, V1, PX_PER_UV]))
