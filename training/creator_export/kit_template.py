"""Writes the template that developers model and animate with: the fitting mannequin on its skeleton, standing on the
floor and looking along +Z."""

import numpy as np
from glb import GlbWriter
from influences import strongest

GREY = 0.32


def write_template(body, path):
    writer = GlbWriter()
    floor = np.array([0.0, body.floor, 0.0])
    count = next(index for index, name in enumerate(body.names) if "Flesh" in name)
    joints = []
    rig = writer.node("Rig")
    for joint in range(count):
        parent = body.parents[joint]
        place = body.rest[joint] - (body.rest[parent] if parent >= 0 else floor)
        joints.append(writer.node(body.names[joint], joints[parent] if parent >= 0 else rig, place))

    limbs = body.influence[:, :count] + body.influence[:, count:] @ (body.flesh_limbs[:, :count])
    used, triangles = np.unique(body.render_faces[::2, 0].reshape(-1, 4), return_inverse=True)
    quads = triangles.reshape(-1, 4)
    spots = body.render_sources[used]
    carriers, weights = strongest(limbs[spots])
    inverse = np.tile(np.eye(4), (count, 1, 1))
    inverse[:, 3, :3] = floor - body.rest[:count]
    writer.json["skins"] = [{
        "joints": joints, "skeleton": joints[0],
        "inverseBindMatrices": writer.accessor(inverse.astype(np.float32), "MAT4"),
    }]  # fmt: skip
    attributes = {
        "POSITION": writer.points(body.skin_points[spots] - floor),
        "NORMAL": writer.accessor(body.skin_normals[spots].astype(np.float32), "VEC3"),
        "TEXCOORD_0": writer.accessor(body.uvs[used].astype(np.float32), "VEC2"),
        "JOINTS_0": writer.accessor(carriers[:, 0::2].astype(np.uint8).copy(), "VEC4"),
        "WEIGHTS_0": writer.accessor(four(weights), "VEC4"),
    }
    faces = np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]], axis=1).reshape(-1).astype(np.uint16)
    writer.json["materials"] = [
        {"name": "Mannequin", "pbrMetallicRoughness": {
            "baseColorFactor": [GREY, GREY, GREY, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.9}}
    ]  # fmt: skip
    primitive = {"attributes": attributes, "indices": writer.accessor(faces), "material": 0}
    writer.json["meshes"] = [{"name": "Mannequin", "primitives": [primitive]}]
    writer.node("Mannequin", mesh=0, skin=0)
    writer.write(path)


def four(weights):
    """The first four of eight shares, at the even places, as shares of 1."""
    first = weights[:, 0::2].astype(np.float32)
    return first / first.sum(axis=1, keepdims=True)
