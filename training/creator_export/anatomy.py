"""Sculpts the muscles of a trained body: how far each lifts the skin, for a body space whose shapes are too coarse to
show them.

Muscles are drawn as outlines on charts of the body, flat maps of its front, its back, its sides and around each limb,
on an `ATHLETE` at rest. `sculpt_muscles` lifts the skin inside the outlines, evens it out as skin does, and divides the
result into what the cage can hold and what is left, which becomes the texture `skin_muscles.png`. """

from dataclasses import dataclass

import numpy as np
import trimesh
from PIL import Image
from scipy.interpolate import CubicSpline
from scipy.sparse import coo_matrix, diags
from scipy.sparse.linalg import LinearOperator, cg
from scipy.spatial import cKDTree

from cuts import push_pull
from export_skins import rasterize
from landmarks import smoothstep
from relief import slopes, tangent_frames

ATHLETE = {
    "caucasian": 1.0, "male": 1.0, "young": 1.0, "maxmuscle": 1.0, "minweight": 0.28, "averageweight": 0.72,
    "minheight": 0.5, "maxheight": 0.5, "idealproportions": 0.8, "uncommonproportions": 0.2, "averagecup": 1.0,
    "averagefirmness": 1.0,
}
"""The body the outlines are drawn on, as weights of the variations of the body space."""
ATHLETE_HEIGHT = 1.819
FINER = 2
"""How often the triangles of the surface are halved for the skin to be lifted smoothly."""
SKIN = 0.0065
"""How far skin and the fat under it even out what is beneath, in metres."""
CAGE = 0.012
"""The same for what the cage holds, whose vertices are further apart."""
TEXTURE_SIZE = 512
STEEPEST = 0.75
"""The slope that the texture holds as 1."""
HOLLOW = (0.022, 0.006, 0.55)
"""How far around light is kept from a hollow, how deep it is where that is at its most, and how much is kept then."""
TRUNK_AXIS = np.array([
    (0.85, 0.038), (0.91, 0.021), (0.97, 0.018), (1.03, 0.030), (1.09, 0.042), (1.15, 0.036), (1.21, 0.031),
    (1.27, 0.029), (1.33, 0.029), (1.39, 0.024), (1.45, 0.018), (1.51, 0.016), (1.57, 0.053),
])
"""The height and the depth of points along the middle of the trunk."""


@dataclass(frozen=True)
class Belly:
    """A muscle: the outline of its left half of the body on a chart, how high it lifts the skin and how far from its
    outline it takes to reach that, in metres. Each of `fades` is where along the chart it starts to flatten, where that
    ends, and the share that is left there. `uneven` is how much higher the left one lies than the right one."""

    chart: str
    outline: tuple
    height: float
    rise: float
    fades: tuple = ()
    uneven: float = 0.0


@dataclass(frozen=True)
class Ridge:
    """A ridge along a line on a chart, or a furrow where `height` is negative: how wide it is, and over which length it
    runs out at its ends."""

    chart: str
    line: tuple
    height: float
    width: float
    ends: float = 0.02


CHEST = {
    "chest": (Belly("front", (
        (0.010, 1.478), (0.008, 1.40), (0.010, 1.335), (0.026, 1.303), (0.062, 1.289), (0.10, 1.297), (0.135, 1.323),
        (0.166, 1.358), (0.192, 1.392), (0.212, 1.418), (0.196, 1.447), (0.150, 1.478), (0.09, 1.490), (0.040, 1.490),
    ), 0.0125, 0.045, ((1.40, 1.49, 0.35),)),),
}
"""The great muscle of the chest, which a female chest does not show."""

ABDOMEN = {
    "abdomen": (Belly("front", (
        (0.006, 1.292), (0.030, 1.290), (0.055, 1.274), (0.064, 1.254), (0.058, 1.243), (0.034, 1.241), (0.006, 1.246),
    ), 0.0055, 0.027, (), 0.0015),
    Belly("front", (
        (0.006, 1.240), (0.030, 1.236), (0.056, 1.237), (0.069, 1.222), (0.071, 1.200), (0.062, 1.187), (0.034, 1.183),
        (0.006, 1.187),
    ), 0.0072, 0.027, (), 0.0025),
    Belly("front", (
        (0.006, 1.181), (0.032, 1.177), (0.060, 1.180), (0.073, 1.163), (0.073, 1.138), (0.064, 1.123), (0.034, 1.119),
        (0.009, 1.124),
    ), 0.0070, 0.027, (), -0.0020),
    Belly("front", (
        (0.006, 1.100), (0.030, 1.112), (0.060, 1.115), (0.074, 1.098), (0.071, 1.05), (0.057, 1.0), (0.036, 0.955),
        (0.008, 0.93),
    ), 0.0050, 0.027)),
    "sheath": (
    Belly("front", (
        (0.004, 1.294), (0.040, 1.290), (0.066, 1.262), (0.076, 1.20), (0.077, 1.12), (0.074, 1.05), (0.050, 0.98),
        (0.006, 0.93),
    ), 0.0036, 0.020),
    Ridge("front", ((0.0, 1.30), (0.0, 1.2), (0.0, 1.125)), -0.0022, 0.006)),
    "oblique": (Belly("side", (
        (38, 1.235), (55, 1.222), (80, 1.21), (103, 1.185), (114, 1.14), (110, 1.095), (95, 1.063), (75, 1.045),
        (55, 1.046), (42, 1.075), (37, 1.15),
    ), 0.0064, 0.036, ((1.14, 1.235, 0.25),)),),
}
"""The straight muscle of the abdomen in its four parts and the sheath around them, the oblique one and the middle."""

RIBS = {"saw": tuple(
    Ridge("side", ((96 - 2 * rib, 1.353 - 0.03 * rib), (82, 1.341 - 0.03 * rib), (67 - 5 * rib, 1.325 - 0.03 * rib)),
          0.0034, 0.0095, 0.03)
    for rib in range(4)
)}
"""The saw muscle, which holds on to the ribs in single strands."""

BACK = {
    "back": (Belly("side", (
        (101, 1.41), (94, 1.36), (97, 1.30), (108, 1.24), (126, 1.185), (150, 1.135), (166, 1.115), (163, 1.2),
        (153, 1.28), (143, 1.335), (125, 1.385),
    ), 0.0060, 0.045, ((1.3, 1.12, 0.35),)),),
    "trapezius": (Belly("back", (
        (0.012, 1.52), (0.013, 1.40), (0.013, 1.245), (0.028, 1.30), (0.050, 1.36), (0.075, 1.405), (0.115, 1.44),
        (0.165, 1.482), (0.13, 1.515), (0.07, 1.54), (0.03, 1.56),
    ), 0.0050, 0.036),),
    "shoulderBlade": (Belly("back", (
        (0.082, 1.395), (0.115, 1.432), (0.165, 1.462), (0.190, 1.44), (0.172, 1.40), (0.14, 1.368), (0.108, 1.352),
        (0.086, 1.368),
    ), 0.0056, 0.036),
    Belly("back", (
        (0.10, 1.338), (0.14, 1.358), (0.182, 1.392), (0.200, 1.385), (0.178, 1.350), (0.135, 1.318), (0.108, 1.318),
    ), 0.0036, 0.024)),
    "spine": (Belly("back", (
        (0.014, 1.25), (0.028, 1.275), (0.045, 1.23), (0.048, 1.16), (0.042, 1.09), (0.027, 1.045), (0.014, 1.05),
    ), 0.0070, 0.026, ((1.12, 1.045, 0.0), (1.18, 1.28, 0.0))),
    Ridge("back", ((0.0, 1.50), (0.0, 1.3), (0.0, 1.1), (0.0, 1.03)), -0.0032, 0.018, 0.05)),
}
"""The broad muscle, the trapezius, the muscles on the shoulder blade, the one that raises the spine, and the spine."""

COLLAR = {"collarbone": (
    Ridge("top", ((0.018, 1.492), (0.05, 1.497), (0.10, 1.505), (0.14, 1.516), (0.172, 1.522)), 0.0042, 0.0068, 0.045),
    Ridge("top", ((0.045, 1.519), (0.08, 1.523), (0.12, 1.532)), -0.0040, 0.011),
)}
"""The collarbone and the hollow above it."""

UPPER_ARM = {
    "deltoid": (Belly("upperArm", (
        (40, -0.085), (2, -0.05), (-16, 0.0), (0, 0.05), (28, 0.095), (56, 0.13), (80, 0.152), (104, 0.13),
        (134, 0.09), (162, 0.045), (178, -0.01), (160, -0.06), (110, -0.085),
    ), 0.0088, 0.034, ((0.035, -0.05, 0.15), (0.075, 0.155, 0.55))),
    Ridge("upperArm", ((38, -0.01), (48, 0.05), (72, 0.125)), -0.0018, 0.006, 0.03),
    Ridge("upperArm", ((128, -0.01), (118, 0.05), (90, 0.125)), -0.0018, 0.006, 0.03)),
    "biceps": (Belly("upperArm", (
        (-36, 0.10), (-52, 0.16), (-46, 0.215), (-18, 0.262), (8, 0.264), (34, 0.225), (43, 0.165), (34, 0.115),
        (10, 0.088), (-15, 0.086),
    ), 0.0100, 0.026),
    Belly("upperArm", (
        (52, 0.155), (63, 0.19), (58, 0.235), (44, 0.255), (44, 0.21), (48, 0.175),
    ), 0.0030, 0.010)),
    "triceps": (Belly("upperArm", (
        (96, 0.085), (84, 0.14), (96, 0.190), (122, 0.212), (146, 0.175), (155, 0.115), (146, 0.062), (120, 0.06),
    ), 0.0085, 0.023),
    Belly("upperArm", (
        (166, 0.06), (163, 0.13), (178, 0.195), (205, 0.222), (232, 0.18), (240, 0.11), (222, 0.055), (192, 0.045),
    ), 0.0085, 0.024)),
}
"""The deltoid and the furrows between its heads, the biceps, the brachialis, and two heads of the triceps."""

FOREARM = {
    "brachioradialis": (Belly("forearm", (
        (20, -0.055), (-6, 0.0), (-14, 0.06), (0, 0.13), (18, 0.165), (36, 0.11), (48, 0.04), (44, -0.03),
    ), 0.0060, 0.018),),
    "extensors": (Belly("forearm", (
        (60, -0.01), (52, 0.06), (48, 0.13), (70, 0.185), (100, 0.16), (118, 0.08), (105, 0.01),
    ), 0.0055, 0.018),),
    "flexors": (Belly("forearm", (
        (-40, 0.015), (-26, 0.07), (-18, 0.13), (-40, 0.19), (-85, 0.18), (-115, 0.11), (-105, 0.04), (-75, 0.005),
    ), 0.0050, 0.020),),
}
"""The brachioradialis, the extensors and the flexors."""

LEG = {
    "quadriceps": (Belly("thigh", (
        (2, 0.03), (-10, 0.12), (-12, 0.27), (-2, 0.355), (8, 0.365), (20, 0.30), (24, 0.17), (14, 0.05),
    ), 0.0070, 0.032, ((0.24, 0.08, 0.0),)),
    Belly("thigh", (
        (38, 0.04), (28, 0.15), (24, 0.30), (24, 0.375), (44, 0.385), (66, 0.33), (78, 0.20), (70, 0.06),
    ), 0.0070, 0.032, ((0.24, 0.08, 0.0),)),
    Belly("thigh", (
        (-18, 0.25), (-10, 0.36), (-14, 0.41), (-36, 0.415), (-54, 0.385), (-48, 0.31), (-30, 0.235),
    ), 0.0095, 0.026, ((0.34, 0.25, 0.0),))),
    "hamstrings": (Belly("thigh", (
        (118, 0.06), (108, 0.20), (112, 0.34), (128, 0.38), (150, 0.33), (168, 0.22), (165, 0.10), (140, 0.04),
    ), 0.0055, 0.036, ((0.22, 0.08, 0.0), (0.27, 0.37, 0.2))),
    Belly("thigh", (
        (178, 0.10), (172, 0.22), (178, 0.33), (195, 0.38), (222, 0.33), (220, 0.21), (205, 0.08),
    ), 0.0055, 0.036, ((0.22, 0.08, 0.0), (0.27, 0.37, 0.2)))),
    "calf": (Belly("calf", (
        (176, 0.0), (130, 0.0), (106, 0.07), (104, 0.15), (128, 0.205), (158, 0.215), (176, 0.17),
    ), 0.0085, 0.028, ((0.10, 0.0, 0.0),)),
    Belly("calf", (
        (184, 0.0), (184, 0.17), (200, 0.225), (232, 0.225), (258, 0.165), (256, 0.07), (230, 0.0),
    ), 0.0095, 0.030, ((0.10, 0.0, 0.0),))),
    "shin": (Belly("calf", (
        (30, 0.05), (18, 0.10), (20, 0.20), (34, 0.26), (56, 0.20), (64, 0.11), (50, 0.055),
    ), 0.0045, 0.018, ((0.11, 0.05, 0.0),)),),
}
"""Three heads of the quadriceps, two of the hamstrings, both heads of the calf and the muscle beside the shin."""

OTHERS = {**ABDOMEN, **RIBS, **BACK, **COLLAR, **UPPER_ARM, **FOREARM, **LEG}
"""The shapes of every muscle but that of the chest, by its name."""


@dataclass(frozen=True)
class Limb:
    """The chart around a limb from one joint to another: across it the angle in degrees from `front` towards `side`,
    down to `least`, and along it the distance from the first joint. A limb is `length` long on its chart if that is
    given. `thickness` is its usual radius, and `within` tells where the chart holds, in shares of the limb."""

    first: str
    last: str
    front: tuple
    side: tuple
    least: float
    thickness: float
    within: tuple
    is_arm: bool
    length: float | None = None


LIMBS = {
    "upperArm": Limb("upperarm01", "lowerarm01", (0, 0, 1), (0, 1, 0), -110.0, 0.050, (-0.42, 1.18), True),
    "forearm": Limb("lowerarm01", "wrist", (0, 1, 0), (1, 0, 0), -150.0, 0.042, (-0.45, 0.95), True),
    "thigh": Limb("upperleg01", "lowerleg01", (0, 0, 1), (1, 0, 0), -120.0, 0.085, (-0.05, 1.05), False, 0.43),
    "calf": Limb("lowerleg01", "foot", (0, 0, 1), (1, 0, 0), 0.0, 0.055, (-0.05, 0.9), False, 0.46),
}
TRUNK_RADIUS = 0.15


class Charts:
    """The places of `points` on the charts of one side of the body: across in metres, and along."""

    def __init__(self, points, normals, joints, on_arms, on_legs, side):
        points, normals = points * [side, 1.0, 1.0], normals * [side, 1.0, 1.0]
        x, y, z = points.T
        mine = x >= 0.0 if side > 0.0 else x > 0.0
        above = mine & (y > 0.85)
        flat = np.stack([x, y], axis=1)
        turned = np.arctan2(x, z - np.interp(y, *TRUNK_AXIS.T))
        beside = mine & (on_arms < 0.12) & (on_legs < 0.8) & (y > 0.9) & (y < 1.45)
        self.side = side
        self.scales = {"front": 1.0, "back": 1.0, "top": 1.0, "side": np.radians(TRUNK_RADIUS)}
        self.places = {
            "front": (flat, above & (normals[:, 2] > -0.25)),
            "back": (flat, above & (normals[:, 2] < 0.25)),
            "top": (flat, mine & (y > 1.4) & (z > 0.0) & ((normals[:, 2] > -0.25) | (normals[:, 1] > 0.2))),
            "side": (np.stack([turned * TRUNK_RADIUS, y], axis=1), beside),
        }
        for name, limb in LIMBS.items():
            self.scales[name] = np.radians(limb.thickness)
            self.places[name] = self.around(limb, points, joints, mine & ((on_arms if limb.is_arm else on_legs) > 0.3))

    @staticmethod
    def around(limb, points, joints, mine):
        start, end = joints[f"{limb.first}.L"], joints[f"{limb.last}.L"]
        length = np.linalg.norm(end - start)
        axis = (end - start) / length
        front = np.array(limb.front) - axis * (axis @ np.array(limb.front))
        front /= np.linalg.norm(front)
        side = np.cross(axis, front)
        side *= np.sign(side @ np.array(limb.side))
        off = points - start
        along = off @ axis
        angle = np.degrees(np.arctan2(off @ side, off @ front))
        angle = np.where(angle < limb.least, angle + 360.0, angle)
        share = along / length
        scale = 1.0 if limb.length is None else limb.length / length
        places = np.stack([np.radians(angle) * limb.thickness, along * scale], axis=1)
        return places, mine & (share > limb.within[0]) & (share < limb.within[1])

    def lift(self, shape):
        """How far `shape` lifts the skin at each point."""
        places, usable = self.places[shape.chart]
        drawn = np.array(shape.outline if isinstance(shape, Belly) else shape.line, dtype=float)
        drawn = drawn * [self.scales[shape.chart], 1.0]
        return (belly if isinstance(shape, Belly) else ridge)(shape, drawn, places, usable, self.side)


def curve(points, closed, count=240):
    """`count` points on a smooth curve through `points`."""
    points = np.concatenate([points, points[:1]]) if closed else points
    steps = np.linalg.norm(np.diff(points, axis=0), axis=1)
    at = np.concatenate([[0.0], np.cumsum(np.sqrt(steps) if closed else steps)])
    spline = CubicSpline(at, points, bc_type="periodic" if closed else "not-a-knot")
    return spline(np.linspace(0.0, at[-1], count, endpoint=not closed))


def inside(outline, points):
    """Which of `points` lie inside of the closed `outline`."""
    within = np.zeros(len(points), dtype=bool)
    for start, end in zip(outline, np.roll(outline, -1, axis=0)):
        passes = (start[1] > points[:, 1]) != (end[1] > points[:, 1])
        crossing = start[0] + (points[passes, 1] - start[1]) * (end[0] - start[0]) / (end[1] - start[1])
        within[passes] ^= points[passes, 0] < crossing
    return within


def belly(shape, outline, places, usable, side):
    outline = curve(outline + [0.0, shape.uneven * side], True)
    near = usable & ((places > outline.min(axis=0)) & (places < outline.max(axis=0))).all(axis=1)
    near = np.flatnonzero(near)
    near = near[inside(outline, places[near])]
    away, _ = cKDTree(outline).query(places[near])
    lift = np.zeros(len(places))
    lift[near] = shape.height * (1.0 - (1.0 - np.clip(away / shape.rise, 0.0, 1.0)) ** 2) ** 0.8
    for start, end, least in shape.fades:
        passed = np.clip((places[near, 1] - start) / (end - start), 0.0, 1.0)
        lift[near] *= 1.0 - (1.0 - least) * passed * passed * (3.0 - 2.0 * passed)
    return lift


def ridge(shape, line, places, usable, _):
    line = curve(line, False)
    reach = 3.0 * shape.width
    near = usable & ((places > line.min(axis=0) - reach) & (places < line.max(axis=0) + reach)).all(axis=1)
    near = np.flatnonzero(near)
    away, closest = cKDTree(line).query(places[near])
    along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    run = smoothstep(0.0, shape.ends, along[closest]) * smoothstep(0.0, shape.ends, along[-1] - along[closest])
    lift = np.zeros(len(places))
    lift[near] = shape.height * np.exp(-((away / shape.width) ** 2)) * run
    return lift


class Skin:
    """Evens values out over a surface as heat spreads, no matter how large its triangles are."""

    def __init__(self, points, faces):
        count = len(points)
        rows, columns, weights = [], [], []
        self.areas = np.full(count, 1e-12)
        for corner in range(3):
            a, b, c = (faces[:, (corner + step) % 3] for step in range(3))
            first, second = points[b] - points[a], points[c] - points[a]
            size = np.linalg.norm(np.cross(first, second), axis=1)
            weight = np.clip(0.5 * (first * second).sum(axis=1) / np.maximum(size, 1e-12), -2.0, 8.0)
            rows += [b, c]
            columns += [c, b]
            weights += [weight, weight]
            self.areas += np.bincount(a, size / 6.0, count)
        off = coo_matrix((np.concatenate(weights), (np.concatenate(rows), np.concatenate(columns))), (count, count))
        off = off.tocsr()
        self.spread = diags(np.asarray(off.sum(axis=1)).ravel()) - off

    def even(self, values, reach):
        """`values` evened out over about `reach` metres."""
        system = diags(self.areas) + self.spread * (reach * reach / 4.0)
        scale = 1.0 / np.maximum(system.diagonal(), 1e-14)
        rough = LinearOperator(system.shape, lambda vector: scale * vector)
        for _ in range(2):
            values, _ = cg(system, self.areas * values, x0=values, rtol=1e-6, maxiter=300, M=rough)
        return values


def athlete(mask, coefficients, components, template, variations):
    """The points `template` on the `ATHLETE`, who stands on the ground."""
    amounts = np.array([ATHLETE.get(name, 0.0) for name in variations])
    shares = np.where(mask, amounts, 1.0).prod(axis=1)
    points = template + np.tensordot(shares @ coefficients, components, axes=1)
    ground = points[:, 1].min()
    return (points - [0.0, ground, 0.0]) * (ATHLETE_HEIGHT / (points[:, 1].max() - ground))


def vertex_normals(points, faces):
    normals = np.cross(points[faces[:, 1]] - points[faces[:, 0]], points[faces[:, 2]] - points[faces[:, 0]])
    total = np.stack([np.bincount(faces.ravel(), np.repeat(normals[:, k], 3), len(points)) for k in range(3)], axis=1)
    return total / np.maximum(np.linalg.norm(total, axis=1, keepdims=True), 1e-12)


def halved(values, faces):
    """`values` at the vertices of triangles, the first three of them places, and the triangles halved `FINER` times."""
    for _ in range(FINER):
        values, faces = trimesh.remesh.subdivide(values, faces)
    return values, faces


def sculpt_muscles(cage, joints, stencils, faces, weights, names, sources, uvs, triangles):
    """Sculpts the muscles of the body with `cage` and `joints` by name. Returns how far those of the chest and all
    others lift each vertex of the cage, in metres, and the texture for what the cage cannot hold: slopes along the
    tangent and the bitangent (red, green), 1 for `STEEPEST`, and how much light hollows keep from the skin (blue)."""
    surface = stencils @ cage
    normals = vertex_normals(surface, faces)
    limbs = [weights[:, [k for k, name in enumerate(names) if name.startswith(starts)]].sum(axis=1)
             for starts in (("upperarm", "lowerarm", "wrist", "finger", "metacarpal"),
                            ("upperleg", "lowerleg", "foot"))]
    fine, small = halved(np.column_stack([surface, normals, *limbs]), faces)
    points, facing = fine[:, :3], fine[:, 3:6]
    facing /= np.maximum(np.linalg.norm(facing, axis=1, keepdims=True), 1e-9)
    skin = Skin(points, small)
    sides = [Charts(points, facing, joints, fine[:, 6], fine[:, 7], side) for side in (1.0, -1.0)]
    lifts = [skin.even(sum(chart.lift(shape) for chart in sides for named in muscles.values() for shape in named), SKIN)
             for muscles in (CHEST, OTHERS)]
    held = [skin.even(lift, CAGE)[: len(cage)] for lift in lifts]
    whole = sum(lifts)
    of_cage = slopes(surface, normals, faces, stencils @ sum(held))
    of_cage, _ = halved(np.column_stack([surface, of_cage]), faces)
    left = slopes(points, facing, small, whole) - of_cage[:, 3:]
    around, depth, most = HOLLOW
    hollow = most * np.clip((skin.even(whole, around) - whole) / depth, 0.0, 1.0)

    tangent, bitangent = tangent_frames(surface, normals, sources, uvs, triangles)
    drawn, covered = rasterize(uvs, triangles, np.column_stack([surface[sources], tangent, bitangent]), TEXTURE_SIZE)
    texels = covered > 0
    away, near = cKDTree(points).query(drawn[texels][:, :3], k=3)
    share = 1.0 / np.maximum(away, 1e-6)
    share /= share.sum(axis=1, keepdims=True)
    slope = (left[near] * share[..., None]).sum(axis=1)
    values = np.zeros((TEXTURE_SIZE, TEXTURE_SIZE, 3), dtype=np.float32)
    for channel, first in enumerate((3, 6)):
        way = drawn[texels][:, first : first + 3]
        way = way / np.maximum(np.linalg.norm(way, axis=1, keepdims=True), 1e-9)
        values[texels, channel] = (slope * way).sum(axis=1) / STEEPEST
    values[texels, 2] = (hollow[near] * share).sum(axis=1)
    values = push_pull(values, covered.astype(np.float32))
    steepest = np.abs(values[..., :2]).max()
    print(f"muscles lift the skin up to {whole.max() * 1000:.1f} mm, steepest slope left {steepest:.2f}")
    colours = values * [127.0, 127.0, 255.0] + [128.0, 128.0, 0.0]
    return held[0], held[1], np.uint8(np.clip(np.round(colours), 0, 255))


def write_texture(image, path):
    Image.fromarray(image, "RGB").save(path, optimize=True)
