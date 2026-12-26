"""Writes what developers model and animate with: the fitting mannequin on its skeleton, with the attachment points of
the body, and a pair of hands on the grips of an item.

The mannequin stands on the floor and looks along +Z. The joints carry empties called `point.` and the name of the
attachment point. The hands belong to the empties `grip.right.handle` and `grip.left.handle`, so that they show how the
hands of a character come to lie on an item when these are moved.
"""

import numpy as np
from glb import GlbWriter
from grasp import JOINTS
from holds import Carried, Grasps
from influences import strongest
from limits import JointLimits
from scipy.spatial.transform import Rotation

GREY = 0.32
GRIPS = {"right": (-0.15, 0.0, 0.0), "left": (0.15, 0.0, 0.0)}
"""Where the palms are in the template of an item, in metres."""
GRASP = "handle"
SHOWN = 0.35
"""How much a hand must move the skin at least for it to be shown as part of the hand."""


def limbs_of(body):
    """How much each joint of the limbs moves each point of the skin, and how many joints these are."""
    count = next(index for index, name in enumerate(body.names) if "Flesh" in name)
    return body.influence[:, :count] + body.influence[:, count:] @ (body.flesh_limbs[:, :count]), count


def add_mesh(writer, name, corners, points, normals, uvs, **more):
    """Adds the mesh `name` with the quads `corners` in one grey. Returns its index."""
    attributes = {
        "POSITION": writer.points(points),
        "NORMAL": writer.accessor(normals.astype(np.float32), "VEC3"),
        "TEXCOORD_0": writer.accessor(uvs.astype(np.float32), "VEC2"),
        **more,
    }
    faces = np.concatenate([corners[:, [0, 1, 2]], corners[:, [0, 2, 3]]], axis=1).reshape(-1).astype(np.uint16)
    if "materials" not in writer.json:
        writer.json["materials"] = [
            {"name": "Mannequin", "pbrMetallicRoughness": {
                "baseColorFactor": [GREY, GREY, GREY, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.9}}
        ]  # fmt: skip
    meshes = writer.json.setdefault("meshes", [])
    meshes.append(
        {"name": name, "primitives": [{"attributes": attributes, "indices": writer.accessor(faces), "material": 0}]}
    )
    return len(meshes) - 1


def write_template(body, path):
    writer = GlbWriter()
    floor = np.array([0.0, body.floor, 0.0])
    limbs, count = limbs_of(body)
    joints = []
    rig = writer.node("Rig")
    for joint in range(count):
        parent = body.parents[joint]
        place = body.rest[joint] - (body.rest[parent] if parent >= 0 else floor)
        joints.append(writer.node(body.names[joint], joints[parent] if parent >= 0 else rig, place))
    carried = Carried(body)
    for name in carried.names:
        joint, place, turn = carried.frame(name)
        at = body.names.index(joint)
        writer.node(f"point.{name}", joints[at], place - body.rest[at], turn.as_quat().tolist())

    used, corners = np.unique(body.render_faces[::2, 0].reshape(-1, 4), return_inverse=True)
    spots = body.render_sources[used]
    carriers, weights = strongest(limbs[spots])
    inverse = np.tile(np.eye(4), (count, 1, 1))
    inverse[:, 3, :3] = floor - body.rest[:count]
    writer.json["skins"] = [{
        "joints": joints, "skeleton": joints[0],
        "inverseBindMatrices": writer.accessor(inverse.astype(np.float32), "MAT4"),
    }]  # fmt: skip
    mesh = add_mesh(
        writer, "Mannequin", corners.reshape(-1, 4), body.skin_points[spots] - floor, body.skin_normals[spots],
        body.uvs[used], JOINTS_0=writer.accessor(carriers[:, 0::2].astype(np.uint8).copy(), "VEC4"),
        WEIGHTS_0=writer.accessor(four(weights), "VEC4"),
    )  # fmt: skip
    writer.node("Mannequin", mesh=mesh, skin=0)
    writer.write(path)


def write_hands(body, path):
    """Writes both hands as they come to an item, each on the empty that marks its grip."""
    writer = GlbWriter()
    carried, grasps = Carried(body), Grasps(body, JointLimits(body.names, body.rest))
    for word, place in GRIPS.items():
        grip = writer.node(f"grip.{word}.{GRASP}", None, place, facing(word).as_quat().tolist())
        corners, points, normals, uvs = hand_of(body, carried, grasps, word)
        writer.node(f"Hand.{word}", grip, mesh=add_mesh(writer, f"Hand.{word}", corners, points, normals, uvs))
    writer.write(path)


def facing(word):
    """The turn of the palm called `word` when it takes a thing between both hands: towards the other one, with the
    fingers to the front."""
    inwards = np.array([1.0 if word == "right" else -1.0, 0.0, 0.0])
    ahead = np.array([0.0, 0.0, 1.0])
    return Rotation.from_matrix(np.stack([np.cross(ahead, inwards), ahead, inwards], axis=1))


def hand_of(body, carried, grasps, word):
    """The skin of a hand that is about to close: its quads, points, normals and UVs, in the axes of its palm."""
    side = {"left": "L", "right": "R"}[word]
    limbs, count = limbs_of(body)
    wrist = body.names.index(f"wrist.{side}")
    turns, places = [Rotation.identity()] * count, body.rest[:count].copy()
    own = {body.names.index(f"{joint}.{side}"): turn for joint, turn in zip(JOINTS, grasps.turns(GRASP, False, side))}
    hand = {wrist}
    for joint in range(count):
        parent = body.parents[joint]
        if parent in hand:
            hand.add(joint)
            turns[joint] = turns[parent] * own.get(joint, Rotation.identity())
            places[joint] = places[parent] + turns[parent].apply(body.rest[joint] - body.rest[parent])
    held = limbs[:, sorted(hand)].sum(axis=1)[body.render_sources]
    quads = body.render_faces[::2, 0].reshape(-1, 4)
    used, corners = np.unique(quads[(held[quads] > SHOWN).all(axis=1)], return_inverse=True)
    spots = body.render_sources[used]
    points, normals = np.zeros((len(spots), 3)), np.zeros((len(spots), 3))
    for joint in range(count):
        share = limbs[spots, joint][:, None]
        points += share * (turns[joint].apply(body.skin_points[spots] - body.rest[joint]) + places[joint])
        normals += share * turns[joint].apply(body.skin_normals[spots])
    _, palm, axes = carried.frame(f"{word}-palm")
    normals = axes.inv().apply(normals)
    normals /= np.linalg.norm(normals, axis=1, keepdims=True)
    return corners.reshape(-1, 4), axes.inv().apply(points - palm), normals, body.uvs[used]


def four(weights):
    """The first four of eight shares, at the even places, as shares of 1."""
    first = weights[:, 0::2].astype(np.float32)
    return first / first.sum(axis=1, keepdims=True)
