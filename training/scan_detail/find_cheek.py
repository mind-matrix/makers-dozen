import sys, numpy as np
from scipy.spatial import cKDTree
d = np.load(sys.argv[1]); out = sys.argv[2]
v, vt, fv, ft = d['v'].astype(np.float64), d['vt'].astype(np.float64), d['fv'], d['ft']
keep = (v[fv][:, :, 2] > 1.5).all(1); fv, ft = fv[keep], ft[keep]
hv = v[np.unique(fv)]
band = hv[(hv[:, 2] > 1.66) & (hv[:, 2] < 1.74)]
centre = np.array([np.median(band[:, 0]), np.median(band[:, 1])])
rad = np.linalg.norm(band[:, :2] - centre, axis=1); nose = band[np.argmax(rad)]
fwd = np.r_[nose[:2] - centre, 0]; fwd /= np.linalg.norm(fwd); side = np.cross([0, 0, 1.0], fwd)
cent = (v[fv[:, 0]] + v[fv[:, 1]] + v[fv[:, 2]]) / 3
tree = cKDTree(cent)
uvs = []
for name, lat, down in [('cheekL', 0.045, 0.02), ('cheekR', -0.045, 0.02)]:
    target = nose + side * lat - np.array([0, 0, down])
    # the front-most triangle whose centre lies on the line through the target along the forward direction
    cand = tree.query_ball_point(target, 0.04)
    c = cent[cand]
    lateral = np.linalg.norm((c - target) - ((c - target) @ fwd)[:, None] * fwd, axis=1)
    t = cand[np.argmin(lateral - 0.001 * (c @ fwd))]
    P = v[fv[t]]; T = vt[ft[t]]
    a3 = np.linalg.norm(np.cross(P[1] - P[0], P[2] - P[0])) / 2
    e1 = T[1] - T[0]; e2 = T[2] - T[0]; a2 = abs(e1[0] * e2[1] - e1[1] * e2[0]) / 2
    m_per_uv = np.sqrt(a3 / a2)
    uvs.append(T.mean(0)); print(name, 'uv', T.mean(0), 'mm per texel at 8192', m_per_uv / 8192 * 1000)
np.save(out, np.array(uvs))
