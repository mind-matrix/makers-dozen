import sys, numpy as np, pandas as pd
src, dst = sys.argv[1], sys.argv[2]
def block(prefix, ncols, dtype):
    rows = []
    for chunk in pd.read_csv(src, sep=r'\s+', header=None, comment='#', names=list(range(5)), dtype=str, chunksize=2_000_000, engine='c'):
        sel = chunk[chunk[0] == prefix]
        if len(sel):
            rows.append(sel.iloc[:, 1:1 + ncols].to_numpy())
    return np.concatenate(rows)
v = block('v', 3, float).astype(np.float32)
vt = block('vt', 2, float).astype(np.float32)
vn = block('vn', 3, float).astype(np.float32)
f = block('f', 3, str)
fv = np.empty((len(f), 3), np.int32); ft = np.empty((len(f), 3), np.int32)
for c in range(3):
    parts = pd.Series(f[:, c]).str.split('/', expand=True)
    fv[:, c] = parts[0].astype(np.int32).to_numpy() - 1
    ft[:, c] = parts[1].astype(np.int32).to_numpy() - 1
np.savez(dst, v=v, vt=vt, vn=vn, fv=fv, ft=ft)
print(v.shape, vt.shape, fv.shape, v.min(0), v.max(0))
