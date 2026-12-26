import json
import struct

import numpy as np
from scipy.spatial.transform import Rotation


class GltfBuilder:
    """Puts a glTF file together from nodes and animations."""

    def __init__(self):
        self.binary = b""
        self.json = {"asset": {"version": "2.0"}, "nodes": [], "bufferViews": [], "accessors": [], "animations": []}

    def accessor(self, values, kind="SCALAR"):
        data = np.asarray(values, dtype=np.float32)
        self.json["bufferViews"].append({"buffer": 0, "byteOffset": len(self.binary), "byteLength": data.nbytes})
        self.json["accessors"].append(
            {"bufferView": len(self.json["bufferViews"]) - 1, "componentType": 5126, "count": len(data), "type": kind}
        )
        self.binary += data.tobytes()
        return len(self.json["accessors"]) - 1

    def node(self, name, parent=None, place=(0.0, 0.0, 0.0), turn=None):
        """Adds a node at `place`, turned by `turn`, both relative to the node `parent`."""
        turn = turn or Rotation.identity()
        self.json["nodes"].append({"name": name, "translation": list(place), "rotation": turn.as_quat().tolist()})
        index = len(self.json["nodes"]) - 1
        if parent is not None:
            self.json["nodes"][parent].setdefault("children", []).append(index)
        return index

    def animation(self, name, times, turns=None, places=None, **extras):
        """Adds an animation that gives the nodes in `turns` and `places` a value at each of `times`."""
        entry = {"name": name, "channels": [], "samplers": [], "extras": extras}
        tracks = [("rotation", "VEC4", turns or {}), ("translation", "VEC3", places or {})]
        for path, kind, tracked in tracks:
            for node, values in tracked.items():
                entry["samplers"].append({"input": self.accessor(times), "output": self.accessor(values, kind)})
                entry["channels"].append(
                    {"sampler": len(entry["samplers"]) - 1, "target": {"node": node, "path": path}}
                )
        self.json["animations"].append(entry)

    def write(self, path):
        self.json["buffers"] = [{"byteLength": len(self.binary)}]
        text = json.dumps(self.json).encode()
        text += b" " * (-len(text) % 4)
        binary = self.binary + b"\0" * (-len(self.binary) % 4)
        chunks = struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(binary), b"BIN\0") + binary
        path.write_bytes(struct.pack("<4sII", b"glTF", 2, 12 + len(chunks)) + chunks)
        return path
