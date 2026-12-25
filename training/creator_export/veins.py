"""Draws the veins under the skin as `skin_veins_0.png` and `skin_veins_1.png`, and lists them in `veins.mdca`.

The veins are the ones anatomy books name, drawn as lines on the same charts of the body as the muscles in `anatomy.py`,
with side branches. No two people have the same ones: each texture holds them all as another person might have them,
with other bends and branches, and in the crook of the arm they join like the letter N in the first and like an M in the
second. A texel holds the way to the middle of the closest vein, which stays sharp when it is drawn larger than it is,
and which vein that is. The creator picks one of the two for every limb and decides how wide each vein is and how
readily it shows.
"""

import dataclasses

import numpy as np
from PIL import Image
from scipy.interpolate import CubicSpline, LinearNDInterpolator
from scipy.ndimage import gaussian_filter1d
from scipy.spatial import cKDTree

from anatomy import Charts, vertex_normals
from container import ArrayWriter
from export_skins import rasterize
from landmarks import smoothstep
from relief import tangent_frames

TEXTURE_SIZE = 1024
REACH = 0.008
"""How far from the middle of a vein the texture holds the way to it, in metres."""
SPACING = 0.001
HELD = 6.5
"""How far from its middle the texture holds a vein, in widths: four of the widest it gets on anyone."""
LAYERS = ((11, 29), (47, 83))
"""The seeds of the veins on the left and on the right in each texture."""
BENDS = 0.0045
"""How far the places that a vein runs through lie from where the books have them, in metres."""
MEANDER = (0.0026, 0.036)
"""How far a vein wanders off its line, and over which length."""
PARTS = ("hand", "forearm", "upperArm", "shoulder", "chest", "belly", "thigh", "calf", "foot", "neck")
"""The parts of the body that veins are listed by, in the order of `VeinNetwork::Part`."""
CALM = {"hand": 0.45, "foot": 0.6}
"""How much less veins bend and wander where bones and tendons keep them in place."""
SINKS = 0.045
"""Over which length a vein grows thinner to nothing where it does not join another but comes up from the depth."""
JOINS = 0.012
"""How close to another a vein has to end to join it."""
BRANCH_LENGTH = (0.030, 0.085)
BRANCH_ANGLE = (28.0, 55.0)
BRANCH_HIDES = 0.26
"""How much less readily a side branch shows than the vein it joins."""
BRANCH_WIDTH = 0.8
"""The width of the widest side branches, as a share of that of the vein they join."""
KINDS = 3
"""How many veins of each name and side are listed: itself, and its branches in two halves."""


@dataclasses.dataclass(frozen=True)
class Vein:
    """A line on a chart, as `anatomy.Belly` has its outline, that starts where the blood comes from. Its `width` is in
    metres, `hides` is from 0, for a vein that everyone shows, to 1, and `branches` is how many smaller ones join it.
    `layer` is the texture that alone has it, for one that only some people have."""

    name: str
    part: str
    chart: str
    line: tuple
    width: float
    hides: float
    branches: int = 0
    layer: int | None = None


VEINS = (
    Vein("dorsal metacarpal 1", "hand", "hand", (
        (-0.016, 0.088), (-0.014, 0.068), (-0.020, 0.045), (-0.024, 0.020)), 0.0019, 0.06),
    Vein("dorsal metacarpal 2", "hand", "hand", (
        (0.001, 0.090), (0.000, 0.070), (-0.006, 0.050), (-0.018, 0.034)), 0.0020, 0.03),
    Vein("dorsal metacarpal 3", "hand", "hand", (
        (0.017, 0.084), (0.015, 0.066), (0.012, 0.046), (0.016, 0.022)), 0.0021, 0.02),
    Vein("dorsal arch", "hand", "hand", (
        (-0.014, 0.060), (-0.002, 0.052), (0.013, 0.052), (0.024, 0.060)), 0.0017, 0.07, 2),
    Vein("dorsal metacarpal 4", "hand", "hand", (
        (0.028, 0.076), (0.025, 0.056), (0.020, 0.034), (0.018, 0.008)), 0.0018, 0.08),
    Vein("cephalic, wrist", "hand", "hand", ((-0.024, 0.024), (-0.024, 0.006), (-0.022, -0.012)), 0.0022, 0.10),
    Vein("cephalic, forearm", "forearm", "forearm", (
        (52, 0.262), (34, 0.225), (12, 0.175), (-4, 0.120), (-12, 0.065), (-2, 0.018), (12, -0.020)), 0.0023, 0.18, 6),
    Vein("accessory cephalic", "forearm", "forearm", (
        (92, 0.215), (72, 0.170), (46, 0.120), (22, 0.070), (6, 0.020)), 0.0018, 0.30, 4),
    Vein("basilic, forearm", "forearm", "forearm", (
        (172, 0.250), (178, 0.200), (196, 0.140), (222, 0.085), (244, 0.030)), 0.0021, 0.26, 5),
    Vein("median antebrachial", "forearm", "forearm", (
        (-88, 0.235), (-76, 0.185), (-64, 0.130), (-58, 0.075), (-50, 0.040)), 0.0018, 0.24, 5),
    Vein("median cubital", "forearm", "forearm", (
        (-10, 0.058), (-30, 0.036), (-56, 0.012), (-84, -0.012)), 0.0023, 0.20, 1, 0),
    Vein("median cephalic", "forearm", "forearm", (
        (-52, 0.046), (-34, 0.024), (-16, -0.004), (-6, -0.030)), 0.0021, 0.20, 0, 1),
    Vein("median basilic", "forearm", "forearm", (
        (-52, 0.046), (-64, 0.022), (-80, -0.002), (-94, -0.028)), 0.0023, 0.19, 1, 1),
    Vein("cephalic, upper arm", "upperArm", "upperArm", (
        (52, 0.272), (47, 0.225), (46, 0.170), (44, 0.120), (30, 0.070), (4, 0.020), (-18, -0.020)), 0.0024, 0.28, 5),
    Vein("over the biceps", "upperArm", "upperArm", (
        (30, 0.262), (10, 0.225), (-6, 0.180), (2, 0.135), (18, 0.095), (28, 0.062)), 0.0019, 0.42, 3),
    Vein("basilic, upper arm", "upperArm", "upperArm", (
        (-66, 0.270), (-78, 0.225), (-86, 0.175), (-92, 0.130)), 0.0021, 0.36, 2),
    Vein("deltoid", "upperArm", "upperArm", ((84, 0.105), (62, 0.070), (40, 0.030), (16, -0.010)), 0.0014, 0.72, 2),
    Vein("groove of the shoulder", "shoulder", "front", (
        (0.196, 1.402), (0.176, 1.432), (0.158, 1.458), (0.140, 1.476)), 0.0020, 0.52),
    Vein("chest", "chest", "front", ((0.052, 1.392), (0.082, 1.418), (0.116, 1.432), (0.150, 1.452)), 0.0013, 0.80, 4),
    Vein("lateral thoracic", "chest", "side", ((72, 1.14), (80, 1.20), (86, 1.27), (92, 1.33)), 0.0015, 0.78, 3),
    Vein("superficial epigastric", "belly", "front", (
        (0.034, 1.130), (0.046, 1.085), (0.052, 1.035), (0.066, 0.985), (0.074, 0.935)), 0.0018, 0.66, 4),
    Vein("superficial circumflex iliac", "belly", "front", (
        (0.118, 1.060), (0.108, 1.015), (0.092, 0.970), (0.080, 0.930)), 0.0015, 0.70, 3),
    Vein("great saphenous, thigh", "thigh", "thigh", (
        (-72, 0.420), (-74, 0.340), (-66, 0.250), (-52, 0.160), (-38, 0.080), (-28, 0.020)), 0.0023, 0.46, 6),
    Vein("anterior accessory saphenous", "thigh", "thigh", (
        (34, 0.360), (26, 0.290), (12, 0.210), (-6, 0.130), (-20, 0.070)), 0.0017, 0.62, 5),
    Vein("great saphenous, calf", "calf", "calf", (
        (306, 0.400), (298, 0.330), (288, 0.250), (280, 0.160), (276, 0.080), (278, 0.010)), 0.0022, 0.34, 6),
    Vein("small saphenous", "calf", "calf", (
        (166, 0.390), (176, 0.310), (184, 0.220), (182, 0.130), (180, 0.050)), 0.0019, 0.44, 5),
    Vein("side of the calf", "calf", "calf", (
        (74, 0.330), (88, 0.260), (108, 0.190), (124, 0.120), (140, 0.060)), 0.0016, 0.56, 4),
    Vein("arch of the foot", "foot", "foot", (
        (0.034, 0.112), (0.014, 0.120), (-0.008, 0.118), (-0.028, 0.108)), 0.0019, 0.12, 4),
    Vein("inner edge of the foot", "foot", "foot", (
        (-0.024, 0.112), (-0.032, 0.080), (-0.036, 0.045), (-0.034, 0.012)), 0.0020, 0.16, 2),
    Vein("outer edge of the foot", "foot", "foot", ((0.034, 0.112), (0.036, 0.075), (0.036, 0.035)), 0.0017, 0.22, 1),
    Vein("external jugular", "neck", "neck", (
        (62, 0.92), (55, 0.70), (46, 0.45), (40, 0.20), (38, 0.04)), 0.0022, 0.58),
)


class VeinCharts:
    """The charts of `anatomy.py` for one side, and those of the back of the hand, the foot and the neck."""

    def __init__(self, points, normals, joints, on_arms, on_legs, on_hands, on_feet, side):
        charts = Charts(points, normals, joints, on_arms, on_legs, side)
        self.scales = {**charts.scales, "hand": 1.0, "foot": 1.0, "neck": 1.0}
        self.places = dict(charts.places)
        self.points = points
        own, facing = points * [side, 1.0, 1.0], normals * [side, 1.0, 1.0]
        mine = own[:, 0] > 0.0
        wrist, middle = joints["wrist.L"], joints["finger3-1.L"]
        along = (middle - wrist) / np.linalg.norm(middle - wrist)
        across = joints["finger5-1.L"] - joints["finger2-1.L"]
        across -= along * (across @ along)
        across /= np.linalg.norm(across)
        back = np.cross(along, across)
        back *= np.sign(back @ [0.6, 0.8, 0.0])
        off = own - wrist
        self.places["hand"] = (np.stack([off @ across, off @ along], axis=1),
                               mine & (on_hands + on_arms > 0.5) & (facing @ back > 0.05) & (off @ along > -0.03))
        ankle, toe = joints["foot.L"], joints["toe2-1.L"]
        ahead = (toe - ankle) * [1.0, 0.0, 1.0]
        ahead /= np.linalg.norm(ahead)
        off = own - ankle
        self.places["foot"] = (np.stack([off @ np.cross([0.0, 1.0, 0.0], ahead), off @ ahead], axis=1),
                               mine & (on_feet > 0.5) & (facing[:, 1] > 0.1))
        low, high = joints["neck01"], joints["head"]
        share = (own[:, 1] - low[1]) / (high[1] - low[1])
        middle = low[2] + share * (high[2] - low[2])
        turned = np.degrees(np.arctan2(own[:, 0], own[:, 2] - middle))
        self.places["neck"] = (np.stack([np.radians(turned) * 0.055, share * (high[1] - low[1])], axis=1),
                               mine & (share > -0.25) & (share < 1.2) & (on_arms < 0.3))
        self.neck = high[1] - low[1]

    def drawn(self, vein):
        line = np.array(vein.line, dtype=float)
        return line * ([np.radians(1.0) * 0.055, self.neck] if vein.chart == "neck" else [self.scales[vein.chart], 1.0])

    def on_skin(self, chart, places):
        """The points of the skin at `places` of a chart; those off it are not numbers."""
        at, usable = self.places[chart]
        low, high = places.min(axis=0) - 0.05, places.max(axis=0) + 0.05
        near = usable & (at > low).all(axis=1) & (at < high).all(axis=1)
        if np.count_nonzero(near) < 4:
            return np.full((len(places), 3), np.nan)
        return LinearNDInterpolator(at[near], self.points[near])(places)


def wandering(line, chance, calm=1.0):
    """`line` in even steps, wandering off to either side as veins do, `calm` times as far."""
    steps = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    fine = np.linspace(0.0, steps[-1], max(int(steps[-1] / SPACING), 4))
    places = CubicSpline(steps, line)(fine)
    ways = np.gradient(places, axis=0)
    ways /= np.maximum(np.linalg.norm(ways, axis=1, keepdims=True), 1e-9)
    amount, length = MEANDER[0] * calm, MEANDER[1]
    noise = gaussian_filter1d(chance.normal(size=len(fine) + 400), length / SPACING / 2.0)[200:-200]
    noise *= amount / max(noise.std(), 1e-9) * smoothstep(0.0, 0.02, np.minimum(fine, steps[-1] - fine))
    across = np.stack([-ways[:, 1], ways[:, 0]], axis=1)
    return places + across * np.clip(noise, -1.8 * amount, 1.8 * amount)[:, None], ways


def branch_of(places, ways, at, side, chance):
    """A smaller vein that joins the one along `places` at the index `at`, from its `side`."""
    turn = np.radians(chance.uniform(*BRANCH_ANGLE)) * side
    back = -ways[at]
    heading = np.arctan2(back[1], back[0]) + turn
    steps = max(int(chance.uniform(*BRANCH_LENGTH) / 0.008), 3)
    line = [places[at]]
    for _ in range(steps):
        heading += chance.normal(0.0, 0.13) - 0.06 * side
        line.append(line[-1] + 0.008 * np.array([np.cos(heading), np.sin(heading)]))
    return np.array(line[::-1])


def rising(count):
    """The width of a vein that comes up from the depth at the first of its `count` points, as a share of its widest."""
    return smoothstep(0.0, SINKS, (np.arange(count) + 1) * SPACING)


def listed(vein, side, kind):
    """The number of a vein in the textures and in `veins.mdca`. 0 stands for none."""
    return 1 + (vein * 2 + side) * KINDS + kind


def drawn_veins(charts, layer, side, seed):
    """Points along the middle of every vein of one side: where, which way it runs, how wide it is, its width there as a
    share of that, and its number."""
    chance = np.random.default_rng(seed)
    main, joining = [], []

    def add(found, chart, places, width, shares, number):
        points = charts.on_skin(chart, places)
        known = np.isfinite(points).all(axis=1)
        if np.count_nonzero(known) < 4:
            return
        points = points[known]
        ways = np.gradient(gaussian_filter1d(points, 2.0, axis=0, mode="nearest"), axis=0)
        ways /= np.maximum(np.linalg.norm(ways, axis=1, keepdims=True), 1e-9)
        same = np.ones(len(points))
        found.append(np.column_stack([points, ways, same * width, shares[known], same * number]))

    for index, vein in enumerate(VEINS):
        line = charts.drawn(vein)
        calm = CALM.get(vein.part, 1.0)
        line[1:-1] += calm * chance.normal(0.0, BENDS, (len(line) - 2, 2)).clip(-1.6 * BENDS, 1.6 * BENDS)
        places, ways = wandering(line, chance, calm)
        if vein.layer is None or vein.layer == layer:
            shares = 0.82 + 0.18 * np.linspace(0.0, 1.0, len(places))
            add(main if vein.layer is None else joining, vein.chart, places, vein.width, shares, listed(index, side, 0))
        count = (vein.branches + 1) // 2
        for branch in range(count):
            at = int((branch + chance.uniform(0.25, 0.75)) / count * (len(places) - 1))
            line, _ = wandering(branch_of(places, ways, at, 1.0 if (branch + layer) % 2 else -1.0, chance), chance)
            if vein.layer is None or vein.layer == layer:
                shares = chance.uniform(0.75, 1.0) * np.linspace(0.6, 1.0, len(line)) * rising(len(line))
                add(joining, vein.chart, line, vein.width * BRANCH_WIDTH, shares, listed(index, side, 1 + branch % 2))
    for vein in main:
        others = cKDTree(np.concatenate([other[:, :3] for other in main if other is not vein]))
        starts, ends = others.query(vein[[0, -1], :3])[0] < JOINS
        vein[:, 7] *= (1.0 if starts else rising(len(vein))) * (1.0 if ends else rising(len(vein))[::-1])
    main, joining = np.concatenate(main), np.concatenate(joining)
    away, near = cKDTree(main[:, :3]).query(joining[:, :3])
    return np.concatenate([main, joining[away > main[near, 6]]])


def paint_layer(layer, trained, normals, joints, parts, drawn, texels):
    """One of the textures: the way to the middle of the closest vein along the tangent and the bitangent, over `REACH`
    (red, green), its number (blue) and its width there as a share of its widest (alpha)."""
    veins = np.concatenate([
        drawn_veins(VeinCharts(trained, normals, joints, *parts, 1.0 - 2.0 * side), layer, side, seed)
        for side, seed in enumerate(LAYERS[layer])])
    points, ways = drawn[texels][:, :3], drawn[texels][:, 3:].reshape(-1, 2, 3)
    ways = ways / np.maximum(np.linalg.norm(ways, axis=2, keepdims=True), 1e-9)
    away, near = cKDTree(veins[:, :3]).query(points, k=24, distance_upper_bound=2.0 * REACH)
    known = near < len(veins)
    vein = veins[np.where(known, near, 0)]
    way = vein[..., :3] - points[:, None]
    way -= vein[..., 3:6] * (way * vein[..., 3:6]).sum(axis=2, keepdims=True)
    flat = np.einsum("tkc,tac->tka", way, ways)
    distance = np.where(known, np.linalg.norm(flat, axis=2) / np.maximum(vein[..., 6] * vein[..., 7], 1e-6), np.inf)
    best = np.argmin(distance, axis=1)
    pick = np.arange(len(points)), best
    held = distance[pick] < HELD
    image = np.zeros((TEXTURE_SIZE, TEXTURE_SIZE, 4), dtype=np.uint8)
    image[..., :2] = 127
    across = np.round(np.clip(flat[pick] / REACH * 0.5 + 0.5, 0.0, 1.0) * 254.0)
    numbered = np.column_stack([across, vein[pick][:, 8], vein[pick][:, 7] * 255.0])
    image[texels] = np.where(held[:, None], numbered, [127, 127, 0, 0])
    print(f"veins {layer}: {len(veins) * SPACING:.1f} m, over {held.mean() * 100:.1f}% of the skin")
    return image


def paint_veins(trained, faces, weights, names, places, sources, uvs, triangles):
    """The textures of the veins of the trained body `trained`, whose joints are at `places` by name."""
    normals = vertex_normals(trained, faces)
    of = lambda *starts: weights[:, [k for k, name in enumerate(names) if name.startswith(starts)]].sum(axis=1)
    parts = (of("upperarm", "lowerarm", "wrist", "finger", "metacarpal"), of("upperleg", "lowerleg", "foot"),
             of("wrist", "finger", "metacarpal"), of("foot", "toe"))
    tangent, bitangent = tangent_frames(trained, normals, sources, uvs, triangles)
    drawn, covered = rasterize(uvs, triangles, np.column_stack([trained[sources], tangent, bitangent]), TEXTURE_SIZE)
    return [paint_layer(layer, trained, normals, places, parts, drawn, covered > 0) for layer in range(len(LAYERS))]


def write_veins(images, folder):
    for layer, image in enumerate(images):
        Image.fromarray(image, "RGBA").save(folder / f"skin_veins_{layer}.png", optimize=True)
    rows = [(PARTS.index(vein.part), side, kind, 0 if vein.layer is None else 1 + vein.layer,
             vein.width * (BRANCH_WIDTH if kind else 1.0), min(vein.hides + (BRANCH_HIDES if kind else 0.0), 0.95))
            for vein in VEINS for side in range(2) for kind in range(KINDS)]
    parts, sides, kinds, layers, widths, hides = (np.array(column) for column in zip(*rows))
    writer = ArrayWriter()
    writer.add("parts", parts.astype(np.uint8))
    writer.add("sides", sides.astype(np.uint8))
    writer.add("branches", kinds.astype(np.uint8))
    writer.add("layers", layers.astype(np.uint8))
    writer.add("widths", widths.astype(np.float32))
    writer.add("hides", hides.astype(np.float32))
    writer.write(folder / "veins.mdca")
