import json, struct, numpy as np
def load(path):
    f = open(path, 'rb'); f.read(8); (n,) = struct.unpack('<Q', f.read(8)); h = json.loads(f.read(n)); base = f.tell()
    out = {}
    for a in h['arrays']:
        f.seek(base + a['offset']); out[a['name']] = np.frombuffer(f.read(a['bytes']), dtype=a['dtype']).reshape(a['shape'])
    return h, out
