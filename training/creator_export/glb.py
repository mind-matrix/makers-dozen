"""Writes glTF files in one piece."""

import json
import struct

import numpy as np

COMPONENTS = {
    np.dtype(kind): code for kind, code in ((np.uint8, 5121), (np.uint16, 5123), (np.uint32, 5125), (np.float32, 5126))
}


class GlbWriter:
    """Puts a glTF file together. What it holds besides nodes and data goes straight into `json`."""

    def __init__(self):
        self.binary = b""
        self.json = {"asset": {"version": "2.0"}, "nodes": [], "bufferViews": [], "accessors": []}

    def view(self, data):
        """Adds bytes. Returns the index of their buffer view."""
        self.binary += b"\0" * (-len(self.binary) % 4)
        self.json["bufferViews"].append({"buffer": 0, "byteOffset": len(self.binary), "byteLength": len(data)})
        self.binary += data
        return len(self.json["bufferViews"]) - 1

    def accessor(self, values, kind="SCALAR", **more):
        """Adds an array, whose type is one that glTF knows. Returns the index of its accessor."""
        view = self.view(values.tobytes())
        self.json["accessors"].append(
            {"bufferView": view, "componentType": COMPONENTS[values.dtype], "count": len(values), "type": kind, **more}
        )
        return len(self.json["accessors"]) - 1

    def points(self, values):
        """Adds the places of points, with the bounds that glTF asks for."""
        values = np.asarray(values, dtype=np.float32)
        return self.accessor(values, "VEC3", min=values.min(axis=0).tolist(), max=values.max(axis=0).tolist())

    def node(self, name, parent=None, place=(0.0, 0.0, 0.0), turn=(0.0, 0.0, 0.0, 1.0), **more):
        """Adds a node at `place`, turned by the quaternion `turn`, both relative to the node `parent`."""
        entry = {"name": name, "translation": np.asarray(place, dtype=float).tolist(), "rotation": list(turn), **more}
        self.json["nodes"].append(entry)
        index = len(self.json["nodes"]) - 1
        if parent is not None:
            self.json["nodes"][parent].setdefault("children", []).append(index)
        return index

    def write(self, path):
        children = {child for node in self.json["nodes"] for child in node.get("children", ())}
        self.json["scenes"] = [{"nodes": [index for index in range(len(self.json["nodes"])) if index not in children]}]
        self.json["scene"] = 0
        self.json["buffers"] = [{"byteLength": len(self.binary)}]
        text = json.dumps({key: value for key, value in self.json.items() if value != []}).encode()
        text += b" " * (-len(text) % 4)
        binary = self.binary + b"\0" * (-len(self.binary) % 4)
        chunks = struct.pack("<I4s", len(text), b"JSON") + text + struct.pack("<I4s", len(binary), b"BIN\0") + binary
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(struct.pack("<4sII", b"glTF", 2, 12 + len(chunks)) + chunks)
        return path
