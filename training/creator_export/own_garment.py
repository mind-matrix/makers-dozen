"""Turns a garment that was modelled around the fitting mannequin into a file that fits every body.

The garment is bound to the skin under it, triangle by triangle, so that it grows, shrinks and bends with that. Loose
cloth gets a few nodes that swing it. Everything is worked out from the shape of the model; what cannot be, such as
what the garment is worn over, is said with options.
"""

import dataclasses

import numpy as np
from accessory_levels import coarser
from broad_fit import BroadFit
from drape import (
    SwingNodes,
    averages,
    chest_that_spans,
    edges_of,
    four_beside,
    held,
    layer_pairs,
    one_hem,
    out_of_the_trunk,
    passes_over,
    smoothstep,
    widened,
)
from fitting import (
    add_broad_fit,
    add_nodes,
    covered_skin,
    pairs_apart,
    rim_of,
    seen_through_openings,
    skin_under,
    smoothed,
    steady,
)
from gltf import KitError
from influences import strongest
from kit_atlas import Atlas
from kit_body import PARTS, normals_of, unit
from kit_model import MOST_POINTS
from rays import first_hits
from scipy.sparse import coo_matrix, csr_matrix
from scipy.sparse.csgraph import connected_components, dijkstra
from scipy.spatial import cKDTree
from trimesh.triangles import closest_point, points_to_barycentric

LAYERS = {"skin": 10, "shoes": 20, "bottom": 30, "top": 40, "outer": 50, "over": 60}
"""As `ClothLayer` in `GarmentWear.h`."""
CLEARANCES = ((15, 0.0012), (25, 0.002), (35, 0.003), (45, 0.0042), (255, 0.005))
"""How far a garment keeps from what lies under it, in metres, by the highest layer that does."""
SKIN, STIFF, STIFF_ON_FLOOR, SPANNING = range(4)
MOST_TRIANGLES, MANY_TRIANGLES = 60000, 20000
COARSER = 0.3
"""The share of its triangles that a garment has when seen from afar."""
TALLEST, SMALLEST = 3.0, 0.02
AROUND = 0.35
"""How far from the body a garment may reach and still count as worn, in metres."""
COVERS = 0.4
"""How much of a part of the body a garment covers at least to count as clothing for it."""
REACH = {"upper-arms": 0.12, "forearms": 0.12, "hands": 0.12, "thighs": 0.30, "shins": 0.30, "feet": 0.12}
FURTHEST_REACH = 0.45
"""How far off the skin cloth still covers it, in metres: the parts that others are close to, and the rest."""
INSIDE = 0.010
"""How far under the skin a garment may lie by mistake."""
LINING = 0.02
"""How far under the outside of a garment its inside lies at most."""
SHOWN_LINING = 0.03
"""How far into a garment one can look, from its hems."""
SOLE = 0.025
"""How high over the floor the soles of shoes keep their shape."""
STEADY = ((0.226, 0.030, -0.060), (0.185, 0.008, 0.190), (0.270, 0.010, 0.150))
"""Three places of the left foot that soles keep to, from the floor."""
THICKEST_FINGER = 0.006
BESIDE_OPENING = 0.02
"""How much further from an opening than the skin in it bare skin is at most, in metres."""
LOOSE = (0.008, 0.03)
"""How far off the skin cloth is when it starts to swing and when it swings freely, in metres."""
SWING, HANGING_SWING = 0.07, 0.11
HELD = (0.004, 0.012)
"""How far off the skin cloth is held by it, and no longer is."""
EASE = (0.02, 0.34)
SPAN = 0.03
SMOOTH, SMOOTH_LOOSE = 0.012, 0.07
"""How far around it cloth evens out what it follows, close to the skin and far from it, in metres."""


@dataclasses.dataclass
class Options:
    """What a garment's shape does not tell. `None` stands for what is guessed."""

    layer: int | None = None
    covers: list | None = None
    stiff: tuple = ()
    tucks_in: bool = False
    swing: float | None = None
    pictures: int = 1024


def quads(faces):
    """Triangles as quads that have their last corner twice."""
    return faces[:, [0, 1, 2, 2]]


def check_size(model):
    size = np.ptp(model.spots, axis=0)
    if size.max() > TALLEST:
        hint = "Apply its scale (Ctrl+A > Scale) and model in metres"
        raise KitError(f"The garment is {size.max():.1f} m large. {hint}: the mannequin is 1.66 m tall.")
    if size.max() < SMALLEST:
        raise KitError(f"The garment is {size.max() * 1000:.1f} mm large. Model it in metres, around the mannequin.")
    if len(model.triangles) > MOST_TRIANGLES or len(model.spot_of) * 1.3 > MOST_POINTS:
        raise KitError(
            f"The garment has {len(model.triangles)} triangles; {MOST_TRIANGLES} are the most, and fewer "
            f"than {MANY_TRIANGLES} are best. Add a Decimate modifier, and bake the detail into its normal "
            "map."
        )
    if len(model.triangles) > MANY_TRIANGLES:
        model.notes.append(f"It has {len(model.triangles)} triangles. Fewer than {MANY_TRIANGLES} draw faster.")


def check_place(model, body):
    """Says what is wrong when the garment is not around the mannequin."""
    around = lambda points: (np.abs(body.bare[0].query(points)[0]) < AROUND).mean()
    if around(model.spots) > 0.9:
        return
    middle = model.spots - [0.0, body.floor, 0.0]
    if around(middle[:, [0, 2, 1]] * [1.0, 1.0, -1.0] + [0.0, body.floor, 0.0]) > 0.9:
        raise KitError("The garment lies on its back. Export it with +Y up.")
    if around(middle * [-1.0, 1.0, -1.0] + [0.0, body.floor, 0.0]) > 0.9:
        raise KitError("The garment faces backwards. Turn it round, so that it faces along -Y in Blender.")
    raise KitError(
        "The garment is not around the mannequin. Model it on the mannequin of the template, without moving "
        "that, and apply the garment's location and rotation (Ctrl+A > All Transforms)."
    )


def check_normals(model, body):
    """Refuses garments that are turned inside out."""
    corners = model.spots[model.faces]
    across = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    _, near = body.bare[0].query(corners.mean(axis=1))
    facing = (across * body.skin_normals[near]).sum(axis=1)
    inwards = -facing[facing < 0.0].sum()
    if inwards > 1.5 * facing[facing > 0.0].sum() and inwards > 0.25 * np.linalg.norm(across, axis=1).sum():
        raise KitError("The garment is inside out. Turn its faces (Edit Mode > Mesh > Normals > Recalculate Outside).")


def without_lining(model, body):
    """The model without its inside, further from its hems than one can look."""
    faces = model.faces
    corners = model.spots[faces]
    middles = corners.mean(axis=1)
    normals = unit(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]))
    _, near = body.bare[0].query(middles)
    out = body.skin_normals[near]
    inwards = np.flatnonzero((normals * out).sum(axis=1) < -0.3)
    distance, hit = first_hits(middles[inwards] + out[inwards] * 1e-5, out[inwards], corners, LINING)
    is_lining = np.zeros(len(faces), dtype=bool)
    is_lining[inwards] = np.isfinite(distance) & ((normals[hit] * out[inwards]).sum(axis=1) > 0.2)
    if not is_lining.any():
        return model
    edges = edges_of(quads(faces))
    count = len(model.spots)
    lengths = np.linalg.norm(model.spots[edges[:, 0]] - model.spots[edges[:, 1]], axis=1) + 1e-9
    outside = np.unique(faces[~is_lining])
    away = dijkstra(csr_matrix((lengths, edges.T), (count, count)), directed=False, indices=outside, min_only=True)
    dropped = is_lining & (away[faces].min(axis=1) > SHOWN_LINING)
    if not dropped.any():
        return model
    model.notes.append(f"{dropped.sum()} triangles of its lining, which nobody sees, are left out.")
    return model.only(np.flatnonzero(~dropped))


def outward(points, normals, body):
    """`normals` that all face away from the skin the cloth lies on, also those of its inside. Skin is on both sides of
    cloth between two fingers; it lies on the closer."""
    _, near = body.bare[0].query(points)
    corners = body.skin_points[body.faces]
    ways = np.concatenate([normals, -normals])
    far, hit = first_hits(np.concatenate([points, points]), ways, corners, LINING)
    skin = body.skin_normals[body.faces[hit, 0]]
    ahead, behind = np.where((skin * ways).sum(axis=1) < 0.0, far, np.inf).reshape(2, -1)
    is_known = np.isfinite(ahead) | np.isfinite(behind)
    is_inside = np.where(is_known, ahead < behind, (normals * body.skin_normals[near]).sum(axis=1) < 0.0)
    return np.where(is_inside[:, None], -normals, normals)


def pieces_of(faces, count):
    """Which connected piece each spot belongs to."""
    pairs = np.concatenate([faces[:, [0, 1]], faces[:, [1, 2]]])
    return connected_components(coo_matrix((np.ones(len(pairs)), pairs.T), (count, count)), directed=False)[1]


def bound(points, normals, body):
    """The three points of the cage each point lies on and their weights. Between two limbs, that is the one that faces
    as the cloth does."""
    middles = body.cage[body.triangles]
    faces = unit(np.cross(middles[:, 1] - middles[:, 0], middles[:, 2] - middles[:, 0]))
    _, candidates = cKDTree(middles.mean(axis=1)).query(points, k=24)
    corners = middles[candidates].reshape(-1, 3, 3)
    closest = closest_point(corners, np.repeat(points, candidates.shape[1], axis=0)).reshape(*candidates.shape, 3)
    far = np.linalg.norm(closest - points[:, None], axis=2)
    turned = np.einsum("pkc,pc->pk", faces[candidates], normals) < 0.0
    best = (far * np.where(turned, 1.6, 1.0) + turned * 5e-4).argmin(axis=1)
    rows = np.arange(len(points))
    chosen = body.triangles[candidates[rows, best]]
    return chosen, points_to_barycentric(body.cage[chosen], closest[rows, best])


def raised(points, faces, height, least):
    """`points` moved out until none is closer to the skin than `least`, with what lies on them."""
    need = np.maximum(least - height, 0.0)
    pairs = cKDTree(points).sparse_distance_matrix(cKDTree(points), 0.012, output_type="coo_matrix")
    most = need.copy()
    np.maximum.at(most, pairs.row, need[pairs.col])
    beside = averages(edges_of(quads(faces)), len(points))
    for _ in range(4):
        most = np.maximum(0.5 * most + 0.5 * (beside @ most), need)
    return most


class Fitted:
    """A garment bound to the body."""

    def __init__(self, model, body, options):
        self.model, self.body, self.options = model, body, options
        self.faces, self.count = model.faces, len(model.spots)
        self.points = model.spots.copy()
        self.normals = outward(self.points, normals_of(self.points, self.faces), body)
        self.is_stiff = self._stiff()
        self.height, self.near = body.height_over(self.points)
        self._check_inside()
        self._cover()
        self._raise()
        self.references, self.weights = bound(self.points, self.normals, body)
        self.holds = np.full(self.count, SKIN)
        self._follow()
        self.is_shoe = self.layer in range(LAYERS["shoes"] - 5, LAYERS["shoes"] + 5) and "feet" in self.parts
        self.offsets = self.points - np.einsum("vk,vkc->vc", self.weights, body.cage[self.references])
        self._keep_stiff()
        if self.is_shoe:
            self._keep_soles()

    def _stiff(self):
        """The spots of the parts that keep their shape."""
        parts = self.model.parts
        unknown = [name for name in self.options.stiff if name not in (*parts, "all")]
        if unknown:
            raise KitError(f'There is no part "{unknown[0]}". The parts are: {", ".join(parts)}.')
        stiff = [index for index, name in enumerate(parts) if name in self.options.stiff or "all" in self.options.stiff]
        found = np.zeros(self.count, dtype=bool)
        found[self.faces[np.isin(self.model.part_of, stiff)]] = True
        return found

    def _check_inside(self):
        inside = (self.height < -INSIDE).mean()
        if inside > 0.15:
            raise KitError(
                f"{inside:.0%} of the garment lies inside of the mannequin. Move it out of the skin "
                "(Shrinkwrap modifier, Above Surface, on the mannequin)."
            )
        if inside > 0.005 or (self.height < 0.0).mean() > 0.005:
            self.model.notes.append(f"{(self.height < 0.0).mean():.0%} of it lay inside of the skin and was moved out.")

    def _cover(self):
        """Works out what of the skin the garment covers, and with that which parts of the body it is for."""
        body, corners = self.body, self.points[self.faces]
        room = np.full(len(body.skin_points), np.inf)
        reach = np.array([REACH.get(part, FURTHEST_REACH) for part in PARTS])[body.part_of]
        close = np.flatnonzero(self._within(body.skin_points, reach))
        ways = body.skin_normals[close]
        far, hit = first_hits(body.skin_points[close] - ways * INSIDE, ways, corners, reach[close] + INSIDE)
        faces_out = (self.normals[self.faces[hit]].sum(axis=1) * ways).sum(axis=1) > 0.0
        parts, arms = np.array(list(PARTS)), ("forearms", "hands")
        is_on_arm = np.isin(parts[body.part_of[self.near[self.faces]]], arms).all(axis=1)
        is_arm = np.isin(parts[body.part_of[close]], ("upper-arms", *arms))
        room[close] = np.where(faces_out & (is_arm | ~is_on_arm[hit]), far - INSIDE, np.inf)
        room[room > reach] = np.inf
        self.room = room
        beneath = covered_skin(room, body.faces, 10.0, 0) & self._within(body.skin_points, reach)
        shares = np.bincount(body.part_of, body.areas * beneath, len(PARTS)) / np.bincount(body.part_of, body.areas)
        found = parts[shares >= COVERS] if (shares >= COVERS).any() else parts[[int(shares.argmax())]]
        if not beneath.any():
            raise KitError(
                "The garment covers none of the skin. Wear stiff things, such as a backpack, as an "
                "item: python creator_kit.py item --help"
            )
        self.parts = self.options.covers or list(found)
        self.beneath, self.shares = beneath, shares
        self.is_loose = float(np.percentile(np.maximum(self.height, 0.0), 75)) > LOOSE[0]
        opening = self._openings()
        gap = body.bare[0].query(opening)[0] if len(opening) else np.zeros(1)
        self.opens_wide = float(np.percentile(gap, 75)) > LOOSE[0]
        self.hidden = beneath
        if self.opens_wide:
            self.hidden = beneath & ~seen_through_openings(body.skin_points, opening, room)
        self.layer = self.options.layer or LAYERS[self._usual_layer()]
        self.clearance = next(far for highest, far in CLEARANCES if self.layer <= highest)

    def _openings(self):
        """The points on those of its rims that bare skin comes out of."""
        rim = self.points[rim_of(self.faces)]
        bare = self.body.skin_points[~self.beneath]
        if len(rim) == 0 or len(bare) == 0:
            return rim[:0]
        gap, _ = self.body.bare[0].query(rim)
        return rim[cKDTree(bare).query(rim)[0] < gap + BESIDE_OPENING]

    def _within(self, skin, reach):
        low, high = self.points.min(axis=0) - reach[:, None], self.points.max(axis=0) + reach[:, None]
        return ((skin > low) & (skin < high)).all(axis=1)

    def _usual_layer(self):
        """The layer that garments for the same parts of the body are usually worn in."""
        parts = set(self.parts)
        if parts & {"chest", "upper-arms"}:
            guess = "top"
        elif parts & {"waist", "hips", "thighs"}:
            guess = "bottom"
        elif "feet" in parts:
            guess = "shoes" if self.points[:, 1].min() < self.body.floor - 0.004 else "skin"
        elif parts & {"head", "neck"}:
            guess = "outer"
        else:
            guess = "skin"
        self.model.notes.append(f'It is taken to be worn as "{guess}". Say --layer if that is wrong.')
        return guess

    def _raise(self):
        soft = ~self.is_stiff
        lift = raised(self.points, self.faces, np.where(soft, self.height, 1.0), self.clearance)
        self.points = self.points + self.body.skin_normals[self.near] * (lift * soft)[:, None]
        self.height = self.height + lift * soft
        if "hands" in self.parts:
            fingers = [index for index, name in enumerate(self.body.names) if name.startswith("finger")]
            on_fingers = self.body.influence[self.near][:, fingers].sum(axis=1) > 0.6
            thick = self.height[on_fingers].max(initial=0.0)
            if thick > THICKEST_FINGER:
                self.model.notes.append(
                    f"It is {thick * 1000:.0f} mm thick around the fingers. Above {THICKEST_FINGER * 1000:.0f} mm they "
                    "cut into each other in a fist."
                )

    def _follow(self):
        """Works out which joints move the cloth: those of the skin under it, evened out the further it hangs off."""
        body, faces = self.body, quads(self.faces)
        influence = np.maximum(np.einsum("vk,vkj->vj", self.weights, body.rig[self.references]), 0.0)
        edges = edges_of(faces)
        spacing = np.linalg.norm(self.points[edges[:, 0]] - self.points[edges[:, 1]], axis=1).mean()
        influence = smoothed(influence, faces, self.count, max(min(passes_over(SMOOTH / spacing), 60), 1))
        beside = averages(np.concatenate([edges, layer_pairs(self.points, faces, edges)]), self.count)
        share = smoothstep(*LOOSE, self.height)[:, None]
        for _ in range(min(passes_over(SMOOTH_LOOSE / spacing), 400) if share.max() > 0.0 else 0):
            influence = influence + (beside @ influence - influence) * 0.5 * share
        influence /= influence.sum(axis=1, keepdims=True)
        if self.is_loose and self.covers("chest", "hips"):
            influence = one_hem(self.points, faces, influence, body)
        self.influence = influence

    def covers(self, *parts):
        return any(part in self.parts for part in parts)

    def _keep_stiff(self):
        """Binds each stiff piece to one place, so that it moves as one."""
        pieces = pieces_of(self.faces, self.count)
        for piece in np.unique(pieces[self.is_stiff]):
            mine = np.flatnonzero((pieces == piece) & self.is_stiff)
            _, near = self.body.bare[0].query(self.points[mine])
            middle = mine[self.height[mine].argmin()]
            self.references[mine], self.weights[mine] = self.references[middle], self.weights[middle]
            self.influence[mine] = self.body.influence[near].mean(axis=0)
            on_cage = self.weights[middle] @ self.body.cage[self.references[middle]]
            self.offsets[mine] = self.points[mine] - on_cage
            self.holds[mine] = STIFF

    def _keep_soles(self):
        """Binds soles to the height of the floor and to three places of the foot."""
        for side in (1.0, -1.0):
            low = self.points[:, 1] < self.body.floor + SOLE
            mine = np.flatnonzero(low & (np.sign(self.points[:, 0]) == side))
            if len(mine) == 0:
                continue
            places = [(place[0] * side, *place[1:]) for place in STEADY]
            self.references[mine], self.weights[mine], self.offsets[mine] = steady(self.points[mine], self.body, places)
            self.offsets[mine, 1] = self.points[mine, 1] - self.body.floor
            self.holds[mine] = STIFF_ON_FLOOR

    def scales(self):
        """Three pairs of points of the cage that tell how large a body is where the garment is, along x, y and z."""
        body = self.body
        used = np.unique(self.references)
        part = body.part_of[used]
        trunk = np.isin(part, [list(PARTS).index(name) for name in ("chest", "waist", "hips")])
        chosen = used[trunk] if trunk.sum() > 30 else used[body.cage[used, 0] > 0.0]
        chosen = chosen if len(chosen) > 3 else used
        places = body.cage[chosen]
        ends = zip(places.argmax(axis=0), places.argmin(axis=0), strict=True)
        return pairs_apart(body, *((chosen[high], chosen[low]) for high, low in ends))

    def hangs_over_legs(self):
        """Whether one could look up into the garment between the legs."""
        crotch = self.body.rest[self.body.joint("upperleg01.L")] * [0.0, 1.0, 1.0] - [0.0, 0.05, 0.0]
        if not self.covers("chest", "waist", "hips") or self.points[:, 1].min() > crotch[1] + 0.05:
            return False
        starts = crotch + np.array([[x, 0.0, z] for x in (-0.02, 0.0, 0.02) for z in (-0.04, 0.0, 0.04)])
        far, _ = first_hits(starts, np.tile([0.0, -1.0, 0.0], (len(starts), 1)), self.points[self.faces], 0.12)
        return np.isfinite(far).mean() < 0.3

    def swing(self, hangs):
        if self.options.swing is not None:
            return self.options.swing
        if self.is_stiff.all() or set(self.parts) <= {"hands", "feet"}:
            return 0.0
        off = np.percentile(np.maximum(self.height[~self.is_stiff], 0.0), 85)
        return float((HANGING_SWING if hangs and not self.covers("chest") else SWING) * smoothstep(*LOOSE, off))

    def on_shoulders(self):
        """How far it stands off the shoulders, for hair to lie on it."""
        body = self.body
        joints = [body.joint(f"{bone}.{side}") for bone in ("clavicle", "shoulder01") for side in "LR"]
        top = (body.influence[:, joints].sum(axis=1) > 0.4) & (body.skin_normals[:, 1] > 0.5) & self.beneath
        return float(np.clip(np.percentile(self.room[top], 90), 0.0, 0.1)) if top.sum() > 20 else 0.0


def write_garment(model, body, writer, options):
    """Adds the arrays of the garment `model` to `writer`. Returns the garment and what the wearer should know."""
    check_size(model)
    check_place(model, body)
    check_normals(model, body)
    model = without_lining(model, body)
    garment = Fitted(model, body, options)
    hangs = garment.hangs_over_legs()
    points, faces = garment.points, quads(garment.faces)
    scales = garment.scales()
    expand = csr_matrix((np.ones(len(model.spot_of)), (np.arange(len(model.spot_of)), model.spot_of)))
    surface = expand @ points
    normals = normals_of(surface, model.triangles)
    carried = expand @ garment.influence
    joints, weights = strongest(np.maximum(carried, 0.0))
    under, away = skin_under(points, garment.normals, faces, garment.influence, body)
    under[garment.is_stiff] = garment.influence[garment.is_stiff]
    skin_joints, skin_weights = strongest(np.maximum(under, 0.0)[model.spot_of])

    writer.add("references", garment.references.astype(np.uint16))
    writer.add("weights", garment.weights.astype(np.float32))
    writer.add("offsets", garment.offsets.astype(np.float32))
    writer.add("scaleReferences", np.array([pair for pair, _ in scales], dtype=np.uint16))
    writer.add("scaleLengths", np.array([length for _, length in scales], dtype=np.float32))
    writer.add("stencilRows", np.arange(len(surface) + 1, dtype=np.uint32))
    writer.add("stencilVertices", model.spot_of.astype(np.uint16))
    writer.add("stencilWeights", np.ones(len(surface), dtype=np.float32))
    writer.add("surfaceJoints", joints)
    writer.add("surfaceWeights", weights)
    writer.add("skinJoints", skin_joints)
    writer.add("skinWeights", skin_weights)
    writer.add("skinNormals", np.round(away[model.spot_of] * 127).astype(np.int8), 1.0 / 127)

    atlas = Atlas(model, options.pictures)
    corners = np.concatenate(
        [model.triangles.reshape(-1, 1), np.round(atlas.uvs.reshape(-1, 2) * 65535).astype(int)], 1
    )
    drawn, at = np.unique(corners, axis=0, return_inverse=True)
    if len(drawn) > MOST_POINTS:
        raise KitError(f"The garment has {len(drawn)} points with its UV seams; {MOST_POINTS} are the most.")
    triangles = at.reshape(-1, 3)
    writer.add("renderSources", drawn[:, 0].astype(np.uint16))
    writer.add("renderUvs", np.clip(drawn[:, 1:], 0, 65535).astype(np.uint16))
    writer.add("triangles", triangles.astype(np.uint16))
    writer.add("coarseTriangles", coarse(surface, normals, model, drawn, triangles).astype(np.uint16))
    writer.add("covered", np.packbits(garment.hidden, bitorder="little"))
    writer.add("under", np.packbits(garment.beneath, bitorder="little"))
    is_hung = hang(writer, garment, scales, hangs)
    writer.add("holds", garment.holds.astype(np.uint8))
    skin = np.einsum("vk,vkc->vc", garment.weights, body.cage[garment.references])
    way = unit(np.einsum("vk,vkc->vc", garment.weights, body.cage_normals[garment.references]))
    is_held = firmly_held(garment)
    widens = widened(points, skin, way, is_held)
    writer.add("widens", np.where(garment.is_stiff[:, None], 0.0, widens).astype(np.float32))
    swing = garment.swing(hangs)
    if swing > 0.002:
        armpits = body.armpits() if garment.covers("chest", "upper-arms") else []
        nodes = SwingNodes(points, faces, is_held, swing, EASE, armpits)
        add_nodes(writer, nodes, expand, points, garment.influence, body, garment.is_stiff, hangs, 0.6)
    writer.add("layer", np.array([garment.layer], dtype=np.uint8))
    bits = sum(1 << list(PARTS).index(part) for part in garment.parts)
    writer.add("parts", np.array([bits], dtype=np.uint16))
    writer.add("tucksIn", np.array([options.tucks_in], dtype=np.uint8))
    writer.add("clearance", np.array([garment.clearance], dtype=np.float32))
    writer.add("onShoulders", np.array([garment.on_shoulders()], dtype=np.float32))
    writer.add("openRings", np.array([9 if garment.opens_wide else 3], dtype=np.uint8))
    for name in ("colours", "normals", "finish"):
        writer.add(name, atlas.file(name))
    return garment, [
        f"covers {', '.join(garment.parts)}; layer {garment.layer}",
        f"{len(triangles)} triangles, hides {body.areas[garment.hidden].sum() / body.areas.sum():.0%} of the skin",
        f"swings up to {swing * 100:.0f} cm" if swing > 0.002 else "does not swing",
        *(["hangs straight from the body's broad shape"] if is_hung else []),
        *(f"note: {note}" for note in model.notes),
    ]


def coarse(surface, normals, model, drawn, triangles):
    """The triangles of the garment as it is seen from afar."""
    spots = drawn[:, 0]
    material = np.zeros(len(drawn), dtype=int)
    material[triangles.ravel()] = np.repeat(model.material_of, 3)
    fewer = coarser(surface[spots], normals[spots], material, triangles, COARSER)
    return fewer if len(fewer) else triangles


def firmly_held(garment):
    """How firmly the body holds each point, from 0 to 1."""
    points = garment.points
    holds = 1.0 - smoothstep(*HELD, garment.height)
    top = points[:, 1].max()
    if garment.covers("chest", "neck", "upper-arms"):
        holds = np.maximum(holds * (points[:, 1] > garment.body.armpits()[0][1]), held(points, garment.body, True))
    else:
        holds = np.maximum(holds, smoothstep(top - 0.055, top - 0.03, points[:, 1]))
    return np.maximum(holds, garment.is_stiff)


def hang(writer, garment, scales, hangs):
    """Hangs loose tops from the broad shape of the back, and skirts from both legs. Returns whether there was any."""
    if not garment.is_loose or garment.is_stiff.all():
        return False
    body, points = garment.body, garment.points
    soft = np.where(garment.is_stiff, 0.0, 1.0)
    fit = BroadFit(points, garment.references, garment.weights, body.cage, body.cage_normals)
    arms = body.on_arms(body.rig)
    if garment.covers("chest"):
        fit.hang_top(body, arms, np.zeros(len(points)))
        chest = chest_that_spans(points, garment.influence, body) * soft
        spanning = np.flatnonzero(chest > 0.01)
        if len(spanning):
            writer.add("ironedVertices", spanning.astype(np.uint16))
            writer.add("ironedHold", np.round(chest[spanning] * 255).astype(np.uint8))
            writer.add("ironedBeside", four_beside(quads(garment.faces), len(points))[spanning].astype(np.uint16))
            writer.add("ironedWays", out_of_the_trunk(points, chest)[spanning].astype(np.float32))
    elif hangs:
        fit.hang_skirt(arms)
        garment.holds[fit.vertices[fit.hold > 127]] = SPANNING
    kept = soft[fit.vertices] > 0.0
    if not kept.any():
        return False
    fit.vertices, fit.hold = fit.vertices[kept], fit.hold[kept]
    fit.spots, fit.shares = fit.spots[kept], fit.shares[kept]
    add_broad_fit(writer, fit, np.ones(3))
    return True
