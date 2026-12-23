"""Reads Anny exports and writes the array files the character creator loads.

An array file is little endian: the magic `MDCA`, a `uint32` format version, a `uint32` array count, then one 64 byte
entry per array (a 32 byte zero padded name, a `uint32` element type, a `uint32` component count, a `uint32` row count,
a `uint32` byte offset from the start of the file, a `uint32` byte length, a `float32` scale and two zero words),
followed by the arrays' bytes, each aligned to 16 bytes. A quantized array's value is its integer times the scale.
"""

import json
import pathlib
import struct

import numpy as np

MAGIC = b"MDCA"
VERSION = 1
ENTRY_SIZE = 64
ALIGNMENT = 16
TYPES = {"float32": 0, "uint32": 1, "uint16": 2, "int16": 3, "uint8": 4, "int8": 5}


class ArrayWriter:
    """Collects named arrays and writes them as one array file."""

    def __init__(self):
        self._entries = []

    def add(self, name, values, scale=1.0):
        """Adds `values`, one row per element, under `name`."""
        values = np.ascontiguousarray(values)
        if len(name) > 31:
            raise ValueError(f"array name too long: {name}")
        rows = values.shape[0]
        components = int(np.prod(values.shape[1:])) if values.ndim > 1 else 1
        self._entries.append((name, TYPES[values.dtype.name], components, rows, scale, values.tobytes()))

    def add_quantized(self, name, values):
        """Adds `values` as 16 bit integers with the scale that spans their range."""
        largest = float(np.abs(values).max()) or 1.0
        scale = largest / 32767.0
        self.add(name, np.round(values / scale).astype(np.int16), scale)

    def add_text(self, name, lines):
        """Adds `lines` as newline separated UTF-8."""
        self.add(name, np.frombuffer("\n".join(lines).encode("utf-8"), dtype=np.uint8))

    def write(self, path):
        """Writes the file, creating its folder."""
        path = pathlib.Path(path)
        path.parent.mkdir(parents=True, exist_ok=True)
        offset = 12 + ENTRY_SIZE * len(self._entries)
        table, blob = b"", b""
        for name, kind, components, rows, scale, data in self._entries:
            padding = -(offset + len(blob)) % ALIGNMENT
            blob += b"\0" * padding
            table += struct.pack(
                "<32sIIIIIfII", name.encode("ascii"), kind, components, rows, offset + len(blob), len(data), scale, 0, 0
            )
            blob += data
        path.write_bytes(MAGIC + struct.pack("<II", VERSION, len(self._entries)) + table + blob)
        print(f"{path}: {path.stat().st_size / 1e6:.2f} MB")


def read_anny(path):
    """Reads the header and arrays of an exported Anny model."""
    with pathlib.Path(path).open("rb") as stream:
        stream.read(8)
        (length,) = struct.unpack("<Q", stream.read(8))
        header = json.loads(stream.read(length))
        base = stream.tell()
        arrays = {}
        for entry in header["arrays"]:
            stream.seek(base + entry["offset"])
            data = np.frombuffer(stream.read(entry["bytes"]), dtype=entry["dtype"])
            arrays[entry["name"]] = data.reshape(entry["shape"])
    return header, arrays


def to_engine(points):
    """Turns Anny's Z up, -Y forward coordinates into the engine's Y up, +Z forward ones."""
    points = np.asarray(points)
    return np.stack([points[..., 0], points[..., 2], -points[..., 1]], axis=-1)


def read_arrays(path):
    """Reads an array file back, scaled, one row per element."""
    data = pathlib.Path(path).read_bytes()
    kinds = {index: name for name, index in TYPES.items()}
    (count,) = struct.unpack_from("<I", data, 8)
    arrays = {}
    for index in range(count):
        entry = struct.unpack_from("<32sIIIIIfII", data, 12 + ENTRY_SIZE * index)
        name, kind, components, rows, offset, _, scale = entry[:7]
        values = np.frombuffer(data, kinds[kind], components * rows, offset).reshape(rows, components)
        arrays[name.rstrip(b"\0").decode()] = values if scale == 1.0 else values * scale
    return arrays
