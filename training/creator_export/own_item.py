"""Turns a developer's model of a thing into an item that characters hold and wear.

Empties say where: `grip.right.handle` is where the right palm lies on the item and how the fingers hold it, with +Z out
of the palm and +Y towards the fingers; `on.left-hip` is the place of the item that lies on that attachment point, with
+Z away from the body and +Y up. Any other empty is a place that a game can ask for by its name. The axes are those of
glTF.

A mesh called `around.left` is not part of the item: the left hand closes around it as well, such as around the fingers
of the right one that is on the grip already.
"""

import numpy as np
from gltf import KitError
from holds import GRASPS, LEFT, TRUNK
from kit_atlas import Atlas
from kit_body import normals_of, unit
from kit_model import MOST_POINTS, corners_of, name_of, read_model
from scipy.spatial import cKDTree
from scipy.spatial.transform import Rotation

HANDS = ("left", "right")
ARM = ("palm", "wrist", "forearm")
POINTS = [*(f"{hand}-{name}" for hand in HANDS for name in (*ARM, *LEFT)), *TRUNK]
SMALLEST, LARGEST = 0.005, 4.0
AROUND_LEAST, AROUND_SPACING, AROUND_SIZE = np.array([-0.091, -0.07, -0.042]), 0.007, (27, 29, 23)
"""The grid around a palm on which the distance to the item is worked out, so that fingers close until they touch it."""
AROUND_SCALE = 0.0005
FAR_FROM_PALM = 0.025
SAMPLED = 0.004
AT_ONCE = 400
INSIDE_WITHIN = 0.03


def rotation_of(matrix):
    return Rotation.from_matrix(matrix[:3, :3] / np.linalg.norm(matrix[:3, :3], axis=0))


def empties(file):
    """The places of the nodes that are there for nothing else, by name."""
    joints = {joint for skin in file.json.get("skins", ()) for joint in skin["joints"]}
    found = {}
    for index, node in enumerate(file.nodes):
        if index in joints or any(key in node for key in ("mesh", "children", "camera", "skin")):
            continue
        name = name_of(file, index)
        if name in found:
            raise KitError(f"There are two empties called {name}. Give each a name of its own.")
        matrix = file.world(index)
        found[name] = matrix[:3, 3], rotation_of(matrix)
    return found


def grips_of(places):
    """The hand, grasp, place and turn of every grip."""
    grips = []
    for name, (place, turn) in places.items():
        if not name.startswith("grip"):
            continue
        parts = name.split(".")
        hand, grasp = parts[1] if len(parts) > 1 else "", parts[2] if len(parts) > 2 else "handle"
        if hand not in HANDS or grasp not in GRASPS or len(parts) > 3:
            raise KitError(
                f"{name} is no name for a grip. Call it grip.right or grip.left, and then how the fingers hold it: "
                f"{', '.join(GRASPS)}. For example grip.right.handle."
            )
        if any(grip[0] == hand for grip in grips):
            raise KitError(f"The {hand} hand has two grips. Leave one.")
        grips.append((hand, grasp, place, turn))
    return grips


def rests_of(places):
    rests = {}
    for name, place in places.items():
        if name.startswith("on."):
            if name[3:] not in POINTS:
                raise KitError(f"{name}: there is no attachment point {name[3:]}. There are: {', '.join(POINTS)}.")
            rests[name[3:]] = place
    return rests


def sampled(corners):
    """Points all over triangles, no further apart than `SAMPLED`, and which triangle each is on."""
    longest = np.linalg.norm(corners - np.roll(corners, 1, axis=1), axis=2).max(axis=1)
    points, owners = [], []
    counts = np.clip(np.ceil(longest / SAMPLED).astype(int), 1, 80)
    for count in np.unique(counts):
        mine = np.flatnonzero(counts == count)
        steps = np.array([(a, b, count - a - b) for a in range(count + 1) for b in range(count + 1 - a)]) / count
        points.append(np.einsum("sk,tkc->tsc", steps, corners[mine]).reshape(-1, 3))
        owners.append(np.repeat(mine, len(steps)))
    return np.concatenate(points), np.concatenate(owners)


def to_triangles(points, corners):
    """How far each point is from the triangle with the corners of the same row."""
    a, ab, ac = corners[:, 0], corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]
    normal = np.cross(ab, ac)
    size = np.maximum((normal * normal).sum(axis=1), 1e-20)
    off = points - a
    second = (np.cross(off, ac) * normal).sum(axis=1) / size
    third = (np.cross(ab, off) * normal).sum(axis=1) / size
    over = (second >= 0) & (third >= 0) & (second + third <= 1)
    distance = np.where(over, np.abs((off * normal).sum(axis=1)) / np.sqrt(size), np.inf)
    for start, end in ((0, 1), (1, 2), (2, 0)):
        first, edge = corners[:, start], corners[:, end] - corners[:, start]
        along = ((points - first) * edge).sum(axis=1) / np.maximum((edge * edge).sum(axis=1), 1e-20)
        nearest = first + edge * np.clip(along, 0.0, 1.0)[:, None]
        distance = np.minimum(distance, np.linalg.norm(points - nearest, axis=1))
    return distance


def is_inside(points, corners):
    """Whether each point is inside of the surface with the triangles `corners`."""
    inside = np.zeros(len(points), dtype=bool)
    for start in range(0, len(points), AT_ONCE):
        a, b, c = (corners[:, k][None] - points[start : start + AT_ONCE, None] for k in range(3))
        la, lb, lc = (np.linalg.norm(side, axis=2) for side in (a, b, c))
        volume = np.einsum("ptc,ptc->pt", a, np.cross(b, c))
        dots = la * lb * lc + (a * b).sum(2) * lc + (b * c).sum(2) * la + (c * a).sum(2) * lb
        inside[start : start + AT_ONCE] = np.arctan2(volume, dots).sum(axis=1) > np.pi
    return inside


def around(corners, place, turn):
    """The distance to the item at every point of the grid around a palm, less than 0 inside, x fastest."""
    steps = [np.arange(count) * AROUND_SPACING for count in AROUND_SIZE]
    z, y, x = np.meshgrid(steps[2], steps[1], steps[0], indexing="ij")
    points = turn.apply(np.stack([x, y, z], axis=-1).reshape(-1, 3) + AROUND_LEAST) + place
    surface, owners = sampled(corners)
    _, near = cKDTree(surface).query(points, k=min(6, len(surface)))
    near = near.reshape(len(points), -1)
    distance = np.min([to_triangles(points, corners[owners[column]]) for column in near.T], axis=0)
    close = np.flatnonzero(distance < INSIDE_WITHIN)
    distance[close] *= np.where(is_inside(points[close], corners), -1.0, 1.0)
    return distance


def tangents_of(points, normals, uvs, triangles):
    """The way along x of the pictures at each point, and the side of y as the fourth."""
    corners, on = points[triangles], uvs[triangles]
    first, second = corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]
    (du1, dv1), (du2, dv2) = (on[:, 1] - on[:, 0]).T, (on[:, 2] - on[:, 0]).T
    size = du1 * dv2 - du2 * dv1
    size = np.where(np.abs(size) < 1e-12, 1e-12, size)[:, None]
    along = (first * dv2[:, None] - second * dv1[:, None]) / size
    up = (second * du1[:, None] - first * du2[:, None]) / size
    total, others = np.zeros_like(points), np.zeros_like(points)
    for corner in range(3):
        np.add.at(total, triangles[:, corner], along)
        np.add.at(others, triangles[:, corner], up)
    total -= normals * (total * normals).sum(axis=1, keepdims=True)
    flat = np.linalg.norm(total, axis=1) < 1e-9
    total[flat] = np.cross(normals[flat], np.array([0.31, 0.87, 0.38]))
    total = unit(total)
    side = np.where((np.cross(normals, total) * others).sum(axis=1) < 0.0, 1.0, -1.0)
    return np.concatenate([total, side[:, None]], axis=1)


def add_places(writer, prefix, places):
    """Adds where the axes of `places` are, each a place and a turn."""
    writer.add(f"{prefix}Places", np.array([place for place, _ in places], dtype=np.float32).reshape(-1, 3))
    writer.add(f"{prefix}Turns", np.array([turn.as_quat() for _, turn in places], dtype=np.float32).reshape(-1, 4))


def add_grips(writer, prefix, grips, corners, others=None):
    """Adds the `grips`, each a hand, a grasp, a place and a turn, on the item with the triangles `corners`. `others`
    are the triangles of what else a hand closes around, by its name."""
    fields = [
        [around(shape, place, turn) for shape in (corners, (others or {}).get(hand, ())) if len(shape)]
        for hand, _, place, turn in grips
    ]
    distances = [np.min(both, axis=0) for both in fields]
    writer.add_text(f"{prefix}grips", [f"{hand}\t{grasp}" for hand, grasp, _, _ in grips])
    add_places(writer, f"{prefix}grip", [grip[2:] for grip in grips])
    writer.add(f"{prefix}gripBox", np.array([*AROUND_LEAST, AROUND_SPACING], dtype=np.float32))
    writer.add(f"{prefix}gripBoxSize", np.array(AROUND_SIZE, dtype=np.uint16))
    steps = np.clip(np.round(np.array(distances) / AROUND_SCALE), -127, 127)
    writer.add(f"{prefix}gripAround", steps.astype(np.int8), AROUND_SCALE)


def check(model):
    size = np.ptp(model.spots, axis=0).max()
    if not SMALLEST < size < LARGEST:
        raise KitError(f"The item is {size:.3g} m large. Model it in metres, and apply its scale (Object > Apply).")


def write_item(file, writer, side):
    """Adds the item in `file` to `writer`, with pictures of `side` texels. Returns what its maker should know."""
    others = {hand: corners_of(file, f"around.{hand}") for hand in HANDS}
    model = read_model(file, opens=True, but=[f"around.{hand}" for hand in HANDS])
    check(model)
    places = empties(file)
    grips, rests = grips_of(places), rests_of(places)
    marks = {name: place for name, place in places.items() if not name.startswith(("grip", "on."))}
    corners = model.spots[model.faces]
    notes = [note.replace("clothes are", "items are") for note in model.notes]

    atlas = Atlas(model, side)
    rows = np.concatenate([model.triangles.reshape(-1, 1), np.round(atlas.uvs.reshape(-1, 2) * 65535).astype(int)], 1)
    drawn, at = np.unique(rows, axis=0, return_inverse=True)
    if len(drawn) > MOST_POINTS:
        raise KitError(f"The item has {len(drawn)} points with its UV seams; {MOST_POINTS} are the most.")
    triangles, uvs = at.reshape(-1, 3), np.clip(drawn[:, 1:], 0, 65535)
    for key, spots in {"": model.spots, **model.opened}.items():
        prefix = "".join(word.capitalize() for word in key.split("."))
        prefix = prefix[:1].lower() + prefix[1:]
        points = spots[model.spot_of]
        normals = normals_of(points, model.triangles)[drawn[:, 0]]
        tangents = tangents_of(points[drawn[:, 0]], normals, uvs / 65535, triangles)
        name = lambda word: prefix + word.capitalize() if prefix else word
        writer.add(name("positions"), points[drawn[:, 0]].astype(np.float32))
        writer.add(name("normals"), np.round(normals * 127).astype(np.int8), 1 / 127)
        writer.add(name("tangents"), np.round(tangents * 127).astype(np.int8), 1 / 127)
    writer.add("uvs", uvs.astype(np.uint16))
    writer.add("triangles", triangles.astype(np.uint16))
    writer.add("colours", atlas.file("colours"))
    writer.add("normalPicture", atlas.file("normals"))
    writer.add("finish", atlas.file("finish"))

    if grips:
        add_grips(writer, "", grips, corners, others)
        for hand, _, place, _ in grips:
            gap = cKDTree(sampled(np.concatenate([corners, others[hand]]))[0]).query(place)[0]
            if gap > FAR_FROM_PALM:
                notes.append(f"the {hand} palm is {gap * 100:.0f} cm away from the item. Move its empty onto it.")
    else:
        notes.append("it has no grips, so it is worn and set down but not held. Add an empty called grip.right.")
    if rests:
        writer.add_text("rests", list(rests))
        add_places(writer, "rest", rests.values())
    if marks:
        writer.add_text("marks", list(marks))
        add_places(writer, "mark", marks.values())
    held = ", ".join(f"{hand} hand ({grasp})" for hand, grasp, _, _ in grips)
    return [
        f"{len(triangles)} triangles{', opens' if model.opened else ''}",
        *([f"held by the {held}"] if held else []),
        *([f"lies on {', '.join(rests)}"] if rests else []),
        *([f"places: {', '.join(marks)}"] if marks else []),
        *(f"note: {note}" for note in notes),
    ]
