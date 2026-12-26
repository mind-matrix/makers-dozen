import numpy as np
from glb import GlbWriter
from scipy.spatial.transform import Rotation


class GltfBuilder(GlbWriter):
    """Puts a glTF file together from nodes and animations."""

    def __init__(self):
        super().__init__()
        self.json["animations"] = []

    def node(self, name, parent=None, place=(0.0, 0.0, 0.0), turn=None):
        """Adds a node at `place`, turned by `turn`, both relative to the node `parent`."""
        return super().node(name, parent, place, (turn or Rotation.identity()).as_quat().tolist())

    def numbers(self, values, kind="SCALAR"):
        return self.accessor(np.asarray(values, dtype=np.float32), kind)

    def animation(self, name, times, turns=None, places=None, **extras):
        """Adds an animation that gives the nodes in `turns` and `places` a value at each of `times`."""
        entry = {"name": name, "channels": [], "samplers": [], "extras": extras}
        tracks = [("rotation", "VEC4", turns or {}), ("translation", "VEC3", places or {})]
        for path, kind, tracked in tracks:
            for node, values in tracked.items():
                entry["samplers"].append({"input": self.numbers(times), "output": self.numbers(values, kind)})
                entry["channels"].append(
                    {"sampler": len(entry["samplers"]) - 1, "target": {"node": node, "path": path}}
                )
        self.json["animations"].append(entry)
