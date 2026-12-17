import sys, numpy as np
import anny_file
from scipy.spatial import cKDTree
from scipy.sparse import coo_matrix, diags

scan_path, anny_path, out_path = sys.argv[1:4]
d = np.load(scan_path)
sv, sfv = d['v'].astype(np.float64), d['fv']
keep = (sv[sfv][:, :, 2] > 1.45).all(1)
sfv = sfv[keep]
used = np.unique(sfv)
remap = -np.ones(len(sv), np.int64); remap[used] = np.arange(len(used))
sv = sv[used]; sfv = remap[sfv]
# scan vertex normals from faces
e1 = sv[sfv[:, 1]] - sv[sfv[:, 0]]; e2 = sv[sfv[:, 2]] - sv[sfv[:, 0]]
fn = np.cross(e1, e2)
sn = np.zeros_like(sv)
for c in range(3):
    np.add.at(sn, sfv[:, c], fn)
sn /= np.linalg.norm(sn, axis=1, keepdims=True) + 1e-12
print('scan head verts', len(sv))

band = sv[(sv[:, 2] > 1.66) & (sv[:, 2] < 1.74)]
centre = np.array([np.median(band[:, 0]), np.median(band[:, 1])])
rad = np.linalg.norm(band[:, :2] - centre, axis=1)
snose = band[np.argmax(rad)]
fwd = np.array([snose[0] - centre[0], snose[1] - centre[1]]); fwd /= np.linalg.norm(fwd)
# rotate scan about z so its forward becomes (0, -1)
ang = np.arctan2(-1.0, 0.0) - np.arctan2(fwd[1], fwd[0])
c, s = np.cos(ang), np.sin(ang)
Rz = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1.0]])
sv = sv @ Rz.T; sn = sn @ Rz.T; snose = snose @ Rz.T

h, a = anny_file.load(anny_path)
av = a['templateVertices'].astype(np.float64)
lab = h['boneLabels']; hi = lab.index('head')
w = a['vertexBoneWeights']; ix = a['vertexBoneIndices']
headw = (w * (ix == hi)).sum(1)
neckw = sum((w * (ix == lab.index(n))).sum(1) for n in ['neck01', 'neck02', 'neck03'])
uv = a['textureCoordinates']; ft = a['faceTextureCoordinates']; af = a['faces']
island = ((uv[ft][:, :, 0] > 0.63) & (uv[ft][:, :, 1] > 0.12) & (uv[ft][:, :, 1] < 0.86)).all(1)
skinface = island & ((headw + neckw)[af] > 0.5).all(1)
skin = np.zeros(len(av), bool); skin[np.unique(af[skinface])] = True
print('anny head skin verts', skin.sum())
anose = av[skin][np.argmin(av[skin][:, 1])]

def width(pts, z):
    sel = pts[np.abs(pts[:, 2] - z) < 0.01]
    return sel[:, 0].max() - sel[:, 0].min()
scale = width(av[skin], anose[2]) / width(sv, snose[2])
sv = (sv - snose) * scale + anose
print('initial scale', scale)

def umeyama(src, dst):
    ms, md = src.mean(0), dst.mean(0)
    xs, xd = src - ms, dst - md
    U, S, Vt = np.linalg.svd(xd.T @ xs / len(src))
    D = np.eye(3); D[2, 2] = np.sign(np.linalg.det(U @ Vt))
    R = U @ D @ Vt
    k = (S * np.diag(D)).sum() / (xs ** 2).sum(1).mean()
    return R, k, md - k * R @ ms

tree = cKDTree(sv)
front = skin & (av[:, 1] < anose[1] + 0.09) & (av[:, 2] > anose[2] - 0.08) & (av[:, 2] < anose[2] + 0.06)
src = av[front]
T = np.eye(4)
cur = src.copy()
for it in range(30):
    dist, idx = tree.query(cur)
    ok = dist < np.percentile(dist, 85)
    R, k, t = umeyama(cur[ok], sv[idx[ok]])
    cur = (k * (R @ cur.T)).T + t
    M = np.eye(4); M[:3, :3] = k * R; M[:3, 3] = t; T = M @ T
print('rigid fit residual mm median %.2f p90 %.2f' % (np.median(dist) * 1000, np.percentile(dist, 90) * 1000))
fitted = (T[:3, :3] @ av.T).T + T[:3, 3]

# mesh graph over skin verts
edges = np.concatenate([af[:, [0, 1]], af[:, [1, 2]], af[:, [2, 0]]])
edges = edges[skin[edges].all(1)]
n = len(av)
A = coo_matrix((np.ones(len(edges) * 2), (np.r_[edges[:, 0], edges[:, 1]], np.r_[edges[:, 1], edges[:, 0]])), shape=(n, n)).tocsr()
A.data[:] = 1.0
deg = np.asarray(A.sum(1)).ravel(); Wm = diags(1.0 / np.maximum(deg, 1)) @ A

def vnormals(p):
    e1 = p[af[:, 1]] - p[af[:, 0]]; e2 = p[af[:, 2]] - p[af[:, 0]]; fnn = np.cross(e1, e2)
    nn = np.zeros_like(p)
    for c in range(3):
        np.add.at(nn, af[:, c], fnn)
    return nn / (np.linalg.norm(nn, axis=1, keepdims=True) + 1e-12)

# ignore the scan above the brows (hair shell) and the eye areas when pulling the shape
brow_z = anose[2] + 0.045
for it, smooth in enumerate([60, 40, 25, 15, 10, 6]):
    nrm = vnormals(fitted)
    dist, idx = tree.query(fitted[skin], k=1)
    target = sv[idx]
    agree = (sn[idx] * nrm[skin]).sum(1) > 0.5
    ok = agree & (dist < 0.02) & (av[skin][:, 2] < brow_z) | (agree & (dist < 0.006))
    disp = np.zeros_like(fitted); wgt = np.zeros(n)
    si = np.where(skin)[0]
    disp[si[ok]] = target[ok] - fitted[si[ok]]; wgt[si[ok]] = 1.0
    for _ in range(smooth):
        disp = Wm @ disp; wgt = Wm @ wgt
        disp[si[ok]] = target[ok] - fitted[si[ok]]; wgt[si[ok]] = 1.0
    blend = np.clip(wgt, 0, 1)[:, None]
    move = np.where(skin[:, None], disp * blend, 0.0)
    # smooth the move itself so the fit keeps Anny's topology even
    for _ in range(smooth // 2):
        move = 0.5 * move + 0.5 * (Wm @ move)
    fitted = fitted + 0.7 * move
    dist, _ = tree.query(fitted[front])
    print('nonrigid %d: front residual median %.2f mm p90 %.2f mm' % (it, np.median(dist) * 1000, np.percentile(dist, 90) * 1000))
np.savez(out_path, fitted=fitted, skin=skin, sv=sv.astype(np.float32), sn=sn.astype(np.float32), sfv=sfv, anose=anose, front=front)
