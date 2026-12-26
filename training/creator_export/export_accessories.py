"""Writes the accessories of the character creator: `accessories/<name>.mdca`, modelled here on an average adult and
bound to the skin around them.

Usage: python3 export_accessories.py DATA_FOLDER [NAME ...]

DATA_FOLDER holds `body.mdca` and gets the folder `accessories`. A file holds each way the accessory can be worn, such
as on the left or the right side, under a prefix like `left/`, and for rings the finger as in `left4/`.
"""

import inspect
import pathlib
import sys
from concurrent.futures import ProcessPoolExecutor

import accessory_eyewear
import accessory_hair
import accessory_headwear
import accessory_jewellery
import accessory_ties
import accessory_wrist
import numpy as np
from accessory_body import HEAD_MIDDLE, Adult
from accessory_levels import coarser
from accessory_shapes import unit, with_normals
from broad_fit import spread_out
from container import ArrayWriter, read_arrays

SIDES = ("left", "right")
FINGERS = range(1, 6)
MODULES = {
    accessory_eyewear: (
        "round_glasses",
        "square_glasses",
        "cat_eye_glasses",
        "aviator_glasses",
        "half_rim_glasses",
        "sports_glasses",
        "eye_patch",
    ),
    accessory_headwear: (
        "beanie",
        "baseball_cap",
        "cap_backwards",
        "bucket_hat",
        "fedora",
        "sun_hat",
        "hard_hat",
        "motorcycle_helmet",
        "bicycle_helmet",
        "hair_band",
        "sweat_band",
        "crown",
        "tiara",
        "headphones",
    ),
    accessory_jewellery: (
        "stud_earring",
        "gem_earring",
        "hoop_earring",
        "drop_earring",
        "helix_ring",
        "nose_stud",
        "nose_ring",
        "septum_ring",
        "brow_barbell",
        "lip_ring",
        "labret_stud",
        "chain_necklace",
        "pendant_necklace",
        "dog_tags",
        "pearl_necklace",
        "choker",
        "band_ring",
        "gem_ring",
        "signet_ring",
    ),
    accessory_wrist: (
        "round_watch",
        "diver_watch",
        "square_watch",
        "smart_watch",
        "bangle",
        "chain_bracelet",
        "bead_bracelet",
        "leather_cuff",
    ),
    accessory_hair: ("barrette", "bobby_pins", "snap_clip", "hair_bow", "flower_clip"),
    accessory_ties: ("necktie", "bow_tie"),
}
ON_BOTH_SIDES = {
    "eye_patch",
    "stud_earring",
    "gem_earring",
    "hoop_earring",
    "drop_earring",
    "helix_ring",
    "nose_stud",
    "nose_ring",
    "brow_barbell",
    "lip_ring",
    "band_ring",
    "gem_ring",
    "signet_ring",
    "round_watch",
    "diver_watch",
    "square_watch",
    "smart_watch",
    "bangle",
    "chain_bracelet",
    "bead_bracelet",
    "leather_cuff",
    "barrette",
    "bobby_pins",
    "snap_clip",
    "hair_bow",
    "flower_clip",
}
"""What can be worn on either side of the body."""
COARSE_SHARE = 0.35
MOST_ANCHORS = 48
JOINTS_EACH = 4
GROUPS_EACH = 4
WIDE = 0.03
"""The reach, in metres, from which on what an accessory holds on to leaves out the ears, which differ too much."""
PRESS_SIZE = (36, 72)
"""The rows, from below the head to above it, and the columns, around it from the front to its left, of the map of how
high hair stands beneath an accessory."""
PRESS_UNIT = 0.0002
PRESS_SLOPE = 0.9
"""How fast hair rises again beside what lies on it: metres up per metre along the head."""
LEAST_HAIR = 0.0008
"""The room for hair beneath what presses on it, in metres."""


def quantized(shares, count):
    """Shares per row as `count` indices and as 255ths that sum up to 255."""
    order = np.argsort(-shares, axis=1)[:, :count]
    if order.shape[1] < count:
        order = np.concatenate([order, np.zeros((len(order), count - order.shape[1]), dtype=int)], axis=1)
        kept = np.zeros((len(order), count))
        kept[:, : shares.shape[1]] = np.take_along_axis(shares, order[:, : shares.shape[1]], axis=1)
    else:
        kept = np.take_along_axis(shares, order, axis=1)
    whole = np.round(kept / kept.sum(axis=1, keepdims=True) * 255.0).astype(int)
    whole[:, 0] += 255 - whole.sum(axis=1)
    return np.where(whole > 0, order, order[:, :1]).astype(np.uint8), whole.astype(np.uint8)


class Binding:
    """What of the skin the pivots of an accessory follow, and which joints carry them."""

    def __init__(self, adult, model, pivots):
        self.starts, self.anchors = [0], []
        holds = model.holds
        if holds is None:
            centres = pivots[spread_out(pivots, model.spacing)]
            shares = (
                np.stack(
                    [
                        np.exp(-2.0 * (np.linalg.norm(pivots - centre, axis=1) / model.spacing) ** 2)
                        for centre in centres
                    ],
                    axis=1,
                )
                + 1e-9
            )
            for centre in centres:
                self._hold(adult, adult.points[adult.nearest(centre)], model.spacing * 1.1)
        else:
            shares = np.ones((len(pivots), len(holds)))
            for index, (centre, reach, share) in enumerate(holds):
                self._hold(adult, np.asarray(centre, dtype=float), reach)
                if share is not None:
                    shares[:, index] = share(pivots) + 1e-9
        if shares.shape[1] > 255:
            raise ValueError("too many places to hold on to")
        self.groups, self.shares = quantized(shares, GROUPS_EACH)
        self.joints, self.pulls = quantized(self._carried(adult, model, pivots), JOINTS_EACH)

    def _hold(self, adult, centre, reach):
        is_near = (np.linalg.norm(adult.points - centre, axis=1) < reach) & adult.has_faces
        near = np.flatnonzero(is_near & ~adult.is_ear if reach > WIDE else is_near)
        if len(near) < 6:
            near = adult.nearest(centre, 12)
        chosen = near[spread_out(adult.points[near], reach * 0.28)]
        if len(chosen) > MOST_ANCHORS:
            chosen = chosen[np.linspace(0, len(chosen) - 1, MOST_ANCHORS).astype(int)]
        self.anchors.append(chosen)
        self.starts.append(self.starts[-1] + len(chosen))

    @staticmethod
    def _carried(adult, model, pivots):
        count = len(adult.names)
        if model.joints == ("head",):
            carried = np.zeros((1, count))
            carried[0, adult.names.index("head")] = 1.0
            return np.repeat(carried, len(pivots), axis=0)
        near = adult.nearest(pivots, 40)
        weights = np.zeros((len(pivots), count))
        rows = np.repeat(np.arange(len(pivots)), near.shape[1] * adult.joints.shape[1])
        np.add.at(weights, (rows, adult.joints[near].reshape(-1)), adult.weights[near].reshape(-1))
        if model.joints is not None:
            weights = np.repeat(weights.mean(axis=0, keepdims=True), len(pivots), axis=0)
        return weights / weights.sum(axis=1, keepdims=True)


def press_map(adult, solid):
    """How high hair stands beneath `solid` in each direction from the middle of the head, in metres."""
    a, b, c = (solid.points[solid.faces[:, corner]] for corner in range(3))
    share = np.random.default_rng(7).random((60, len(a), 2))
    share = np.where(share.sum(axis=2, keepdims=True) > 1.0, 1.0 - share, share)
    points = (a + (b - a) * share[..., :1] + (c - a) * share[..., 1:]).reshape(-1, 3) - np.array(HEAD_MIDDLE)
    away = np.linalg.norm(points, axis=1)
    ways = points / away[:, None]
    rows, columns = PRESS_SIZE
    row = np.clip(((np.degrees(np.arcsin(ways[:, 1])) + 90.0) / 180.0 * rows).astype(int), 0, rows - 1)
    column = ((np.degrees(np.arctan2(ways[:, 0], ways[:, 2])) % 360.0) / 360.0 * columns).astype(int) % columns
    nearest = np.full(rows * columns, np.inf)
    np.minimum.at(nearest, row * columns + column, away)
    rises = np.radians((np.arange(rows) + 0.5) / rows * 180.0 - 90.0)
    turns = np.radians((np.arange(columns) + 0.5) / columns * 360.0)
    centres = np.stack(
        np.broadcast_arrays(
            np.sin(turns)[None] * np.cos(rises)[:, None],
            np.sin(rises)[:, None],
            np.cos(turns)[None] * np.cos(rises)[:, None],
        ),
        axis=2,
    ).reshape(-1, 3)
    skull = adult.skull(centres)
    room = np.where(np.isfinite(nearest), np.maximum(nearest - skull - 0.0015, LEAST_HAIR), 1.0)
    along = np.arccos(np.clip(centres @ centres.T, -1.0, 1.0)) * skull[None]
    beside = np.maximum(along - 0.004, 0.0) * PRESS_SLOPE
    return (room[None] + beside).min(axis=1).reshape(rows, columns)


def add_variant(writer, adult, prefix, model):
    solid = model.solid
    sources, normals, faces = with_normals(solid)
    pivots, pivot_of = np.unique(np.round(solid.pivots[sources] * 1e6).astype(np.int64), axis=0, return_inverse=True)
    pivots, pivot_of = pivots / 1e6, pivot_of.reshape(-1)
    points, materials = solid.points[sources], solid.materials[sources]
    if len(points) > 65535:
        raise ValueError(f"{prefix}: too many vertices")
    binding = Binding(adult, model, pivots)
    near = adult.nearest(pivots, 12)
    facing = unit(adult.normals[near].mean(axis=1))
    heights = ((pivots - adult.points[near[:, 0]]) * adult.normals[near[:, 0]]).sum(axis=1)
    add = lambda name, values: writer.add(prefix + name, values)
    writer.add_quantized(prefix + "pivots", pivots)
    add("pivotWays", np.round(facing * 127.0).astype(np.int8))
    writer.add_quantized(prefix + "pivotHeights", heights[:, None])
    add("pivotGroups", binding.groups)
    add("pivotShares", binding.shares)
    add("pivotJoints", binding.joints)
    add("pivotWeights", binding.pulls)
    for name, moves in (("ups", model.up), ("alongs", model.along), ("grows", model.grow)):
        if moves is not None:
            writer.add_quantized(prefix + name, moves(pivots))
    anchors = np.concatenate(binding.anchors)
    add("groupStarts", np.array(binding.starts, dtype=np.uint32))
    add("anchors", anchors.astype(np.uint16))
    writer.add_quantized(prefix + "anchorRests", adult.points[anchors])
    writer.add_quantized(prefix + "offsets", points - pivots[pivot_of])
    add("pivotOf", pivot_of.astype(np.uint16))
    add("normals", np.round(normals * 127.0).astype(np.int8))
    writer.add_quantized(prefix + "places", solid.places[sources])
    add("materials", materials.astype(np.uint8))
    add("triangles", faces.astype(np.uint16))
    add("coarse", coarser(points, normals, materials, faces, COARSE_SHARE).astype(np.uint16))
    if model.presses:
        writer.add(
            prefix + "press",
            np.minimum(np.round(press_map(adult, solid) / PRESS_UNIT), 255).astype(np.uint8),
            PRESS_UNIT,
        )
    return len(faces)


def mirrored(model):
    """`model`, made for the left side, on the right one."""
    flip = np.array([-1.0, 1.0, 1.0])
    turned = lambda moves: None if moves is None else (lambda pivots: moves(pivots * flip) * flip)
    holds = (
        None
        if model.holds is None
        else [
            (
                np.asarray(centre) * flip,
                reach,
                None if share is None else (lambda pivots, share=share: share(pivots * flip)),
            )
            for centre, reach, share in model.holds
        ]
    )
    return type(model)(
        **{
            **vars(model),
            "solid": model.solid.mirrored(),
            "holds": holds,
            "up": turned(model.up),
            "along": turned(model.along),
            "grow": turned(model.grow),
        }
    )


def variants(adult, function, name):
    """The ways `function`'s accessory can be worn: a prefix and the model of each."""
    if name not in ON_BOTH_SIDES:
        yield "", function(adult)
        return
    options = inspect.signature(function).parameters
    for side in SIDES:
        for finger in FINGERS if "number" in options else (None,):
            arguments = {} if finger is None else {"number": finger}
            if "is_right" in options:
                arguments["is_right"] = side == "right"
            model = function(adult, **arguments)
            yield side + ("" if finger is None else str(finger)) + "/", model if side == "left" else mirrored(model)


def export(folder, module, name):
    """Writes the accessory that the function `name` of the module called `module` makes."""
    adult = Adult(read_arrays(folder / "body.mdca"))
    writer = ArrayWriter()
    triangles = 0
    for prefix, model in variants(adult, getattr(sys.modules[module], name), name):
        triangles = max(triangles, add_variant(writer, adult, prefix, model))
    settings = [
        -1.0 if model.clearance is None else model.clearance,
        model.lies,
        model.keeps_size,
        model.over_hair,
        model.growth,
    ]
    writer.add("settings", np.array(settings, dtype=np.float32))
    writer.add("pressMiddle", np.array(HEAD_MIDDLE, dtype=np.float32))
    writer.write(folder / "accessories" / f"{name}.mdca")
    return f"{name}: {triangles} triangles"


def main():
    folder = pathlib.Path(sys.argv[1])
    wanted = sys.argv[2:]
    with ProcessPoolExecutor() as workers:
        results = [
            workers.submit(export, folder, module.__name__, name)
            for module, names in MODULES.items()
            for name in names
            if not wanted or name in wanted
        ]
        for result in results:
            print(result.result())


if __name__ == "__main__":
    main()
