"""Reads what the kit needs of a glTF file, `.glb` or `.gltf`: meshes, skins, pictures and animations."""

import base64
import json
import pathlib
import struct
import urllib.parse

import numpy as np
from scipy.interpolate import interp1d
from scipy.spatial.transform import Rotation, Slerp

KINDS = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
AXES = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
TRIANGLES = 4
READ_EXTENSIONS = {
    "KHR_materials_specular", "KHR_materials_ior", "KHR_materials_sheen", "KHR_texture_transform",
    "KHR_materials_unlit", "KHR_materials_clearcoat", "KHR_materials_emissive_strength",
}  # fmt: skip


class KitError(ValueError):
    """A model that cannot be used, why, and what to do about it."""


class Gltf:
    """A glTF file. A node is named as in the program it was made with."""

    def __init__(self, path):
        self.path = pathlib.Path(path)
        try:
            data = self.path.read_bytes()
        except OSError as failure:
            raise KitError(f"{path} cannot be read: {failure.strerror}.") from failure
        self.binary = b""
        if data[:4] == b"glTF":
            data = self._chunks(data)
        try:
            self.json = json.loads(data)
        except ValueError as failure:
            raise KitError(f"{path} is no glTF file. Export it as glTF binary (.glb).") from failure
        needed = set(self.json.get("extensionsRequired", ())) - READ_EXTENSIONS
        if needed:
            raise KitError(f"{path} needs {', '.join(sorted(needed))}. Export it without compression.")
        self._buffers = [self._buffer(entry) for entry in self.json.get("buffers", ())]
        self.nodes = self.json.get("nodes", [])
        self.names = [node.get("name", f"node {index}") for index, node in enumerate(self.nodes)]
        self.parents = [-1] * len(self.nodes)
        for index, node in enumerate(self.nodes):
            for child in node.get("children", ()):
                self.parents[child] = index

    def _chunks(self, data):
        text, at = b"{}", 12
        while at + 8 <= len(data):
            size, kind = struct.unpack_from("<I4s", data, at)
            if kind == b"JSON":
                text = data[at + 8 : at + 8 + size]
            elif kind == b"BIN\0":
                self.binary = data[at + 8 : at + 8 + size]
            at += 8 + size
        return text

    def _buffer(self, entry):
        return self.binary if "uri" not in entry else self._resource(entry["uri"])

    def _resource(self, uri):
        if uri.startswith("data:"):
            return base64.b64decode(uri.split(",", 1)[1])
        path = self.path.parent / urllib.parse.unquote(uri)
        if not path.is_file():
            raise KitError(f"{self.path} needs {path.name}, which is not beside it. Export it as glTF binary (.glb).")
        return path.read_bytes()

    def _view(self, index):
        view = self.json["bufferViews"][index]
        start = view.get("byteOffset", 0)
        return self._buffers[view["buffer"]][start : start + view["byteLength"]], view.get("byteStride", 0)

    def accessor(self, index):
        """The numbers of an accessor, one row an element; whole numbers that stand for shares become them."""
        entry = self.json["accessors"][index]
        kind, axes, count = KINDS[entry["componentType"]], AXES[entry["type"]], entry["count"]
        if "bufferView" in entry:
            values = self._strided(entry["bufferView"], entry.get("byteOffset", 0), kind, axes, count)
        else:
            values = np.zeros((count, axes), dtype=kind)
        if "sparse" in entry:
            sparse = entry["sparse"]
            spots, new = sparse["indices"], sparse["values"]
            places = self._strided(
                spots["bufferView"], spots.get("byteOffset", 0), KINDS[spots["componentType"]], 1, sparse["count"]
            )
            values[places[:, 0]] = self._strided(
                new["bufferView"], new.get("byteOffset", 0), kind, axes, sparse["count"]
            )
        if entry.get("normalized"):
            values = np.maximum(values / float(np.iinfo(kind).max), -1.0)
        return values

    def _strided(self, view, offset, kind, axes, count):
        data, stride = self._view(view)
        size = np.dtype(kind).itemsize * axes
        rows = np.ndarray((count, size), np.uint8, data, offset, (stride or size, 1))
        return np.frombuffer(rows.tobytes(), kind).reshape(count, axes).copy()

    def image(self, index):
        """The bytes of the picture of a texture."""
        source = self.json["images"][self.json["textures"][index]["source"]]
        return self._resource(source["uri"]) if "uri" in source else bytes(self._view(source["bufferView"])[0])

    def local(self, index):
        """The matrix of a node relative to its parent."""
        node = self.nodes[index]
        if "matrix" in node:
            return np.array(node["matrix"], dtype=float).reshape(4, 4).T
        matrix = np.eye(4)
        turn = Rotation.from_quat(node.get("rotation", (0.0, 0.0, 0.0, 1.0))).as_matrix()
        matrix[:3, :3] = turn * np.array(node.get("scale", (1.0, 1.0, 1.0)))
        matrix[:3, 3] = node.get("translation", (0.0, 0.0, 0.0))
        return matrix

    def world(self, index):
        """The matrix of a node."""
        parent = self.parents[index]
        return self.local(index) if parent < 0 else self.world(parent) @ self.local(index)

    def rests(self):
        """The matrix of every joint of the skins at rest, by its name."""
        found = {}
        for skin in self.json.get("skins", ()):
            if "inverseBindMatrices" not in skin:
                continue
            for joint, inverse in zip(skin["joints"], self.accessor(skin["inverseBindMatrices"])):
                found[self.names[joint]] = np.linalg.inv(inverse.reshape(4, 4).T.astype(float))
        return found

    def animations(self):
        """The name, extras and channels of every animation."""
        for index, entry in enumerate(self.json.get("animations", ())):
            yield entry.get("name", f"animation {index}"), entry.get("extras") or {}, entry

    def seconds(self, animation):
        """When the last key of `animation` is."""
        return max(float(self.accessor(sampler["input"])[-1, 0]) for sampler in animation["samplers"])

    def sampled(self, animation, times):
        """The place and turn of each node that `animation` moves, at `times`."""
        places, turns = {}, {}
        for channel in animation["channels"]:
            node, path = channel["target"].get("node"), channel["target"]["path"]
            if node is None or path not in ("translation", "rotation"):
                continue
            sampler = animation["samplers"][channel["sampler"]]
            keys = self.accessor(sampler["input"])[:, 0].astype(float)
            values = self.accessor(sampler["output"]).astype(float)
            if sampler.get("interpolation") == "CUBICSPLINE":
                values = values[1::3]
            within = np.clip(times, keys[0], keys[-1])
            holds = sampler.get("interpolation") == "STEP"
            if len(keys) == 1:
                picked = np.repeat(values, len(times), axis=0)
            elif holds or path == "translation":
                picked = interp1d(keys, values, axis=0, kind="previous" if holds else "linear")(within)
            else:
                picked = Slerp(keys, Rotation.from_quat(values))(within).as_quat()
            (places if path == "translation" else turns)[node] = picked
        return places, turns
