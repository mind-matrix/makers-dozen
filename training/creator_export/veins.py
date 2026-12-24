"""Draws the veins under the skin as the texture `skin_veins.png`.

The veins are the ones anatomy books name, drawn as lines on the same charts of the body as the muscles in `anatomy.py`,
with side branches that differ between left and right. Each has a width, and how far the veins have to fill, or the fat
over them has to go, until it shows: those on the back of the hand show on almost everyone, those on the belly on next to
nobody. A texel holds the way to the middle of the closest vein, which stays sharp when it is drawn larger than it is.
"""

import dataclasses

import numpy as np
from PIL import Image
from scipy.interpolate import CubicSpline, LinearNDInterpolator
from scipy.ndimage import gaussian_filter1d
from scipy.spatial import cKDTree

from anatomy import Charts, vertex_normals
from export_skins import rasterize
from landmarks import smoothstep
from relief import tangent_frames

TEXTURE_SIZE = 1024
REACH = 0.008
"""How far from the middle of a vein the texture holds the way to it, in metres."""
WIDEST = 0.004
"""The width that the texture holds as 1."""
SPACING = 0.001
FADES = (3.3, 4.0)
"""Where a vein fades from the texture, in widths from its middle."""
MEANDER = (0.0026, 0.036)
"""How far a vein wanders off its line, and over which length."""
BRANCH_LENGTH = (0.030, 0.085)
BRANCH_ANGLE = (28.0, 55.0)
BRANCH_HIDES = 0.26
"""How much less readily a side branch shows than the vein it joins."""


@dataclasses.dataclass(frozen=True)
class Vein:
    """A line on a chart, as `anatomy.Belly` has its outline, that starts where the blood comes from. Its `width` is in
    metres, `hides` is from 0, for a vein that everyone shows, to 1, and `branches` is how many smaller ones join it."""

    name: str
    chart: str
    line: tuple
    width: float
    hides: float
    branches: int = 0


VEINS = (
    Vein("dorsal metacarpal 1", "hand", ((-0.016, 0.088), (-0.014, 0.068), (-0.020, 0.045), (-0.024, 0.020)), 0.0019, 0.06),
    Vein("dorsal metacarpal 2", "hand", ((0.001, 0.090), (0.000, 0.070), (-0.006, 0.050), (-0.018, 0.034)), 0.0020, 0.03),
    Vein("dorsal metacarpal 3", "hand", ((0.017, 0.084), (0.015, 0.066), (0.012, 0.046), (0.016, 0.022)), 0.0021, 0.02),
    Vein("dorsal arch", "hand", ((-0.014, 0.060), (-0.002, 0.052), (0.013, 0.052), (0.024, 0.060)), 0.0017, 0.07, 2),
    Vein("dorsal metacarpal 4", "hand", ((0.028, 0.076), (0.025, 0.056), (0.020, 0.034), (0.018, 0.008)), 0.0018, 0.08),
    Vein("cephalic, wrist", "hand", ((-0.024, 0.024), (-0.024, 0.006), (-0.022, -0.012)), 0.0022, 0.10),
    Vein("cephalic, forearm", "forearm", (
        (52, 0.262), (34, 0.225), (12, 0.175), (-4, 0.120), (-12, 0.065), (-2, 0.018), (12, -0.020)), 0.0023, 0.18, 6),
    Vein("accessory cephalic", "forearm", ((92, 0.215), (72, 0.170), (46, 0.120), (22, 0.070), (6, 0.020)), 0.0018, 0.30, 4),
    Vein("basilic, forearm", "forearm", (
        (172, 0.250), (178, 0.200), (196, 0.140), (222, 0.085), (244, 0.030)), 0.0021, 0.26, 5),
    Vein("median antebrachial", "forearm", ((-88, 0.235), (-76, 0.185), (-64, 0.130), (-58, 0.075), (-50, 0.040)), 0.0018, 0.24, 5),
    Vein("median cubital", "forearm", ((-10, 0.058), (-30, 0.036), (-56, 0.012), (-84, -0.012)), 0.0023, 0.20, 1),
    Vein("cephalic, upper arm", "upperArm", (
        (52, 0.272), (47, 0.225), (46, 0.170), (44, 0.120), (30, 0.070), (4, 0.020), (-18, -0.020)), 0.0024, 0.28, 5),
    Vein("over the biceps", "upperArm", (
        (30, 0.262), (10, 0.225), (-6, 0.180), (2, 0.135), (18, 0.095), (28, 0.062)), 0.0019, 0.42, 3),
    Vein("basilic, upper arm", "upperArm", ((-66, 0.270), (-78, 0.225), (-86, 0.175), (-92, 0.130)), 0.0021, 0.36, 2),
    Vein("deltoid", "upperArm", ((84, 0.105), (62, 0.070), (40, 0.030), (16, -0.010)), 0.0014, 0.72, 2),
    Vein("groove of the shoulder", "front", ((0.196, 1.402), (0.176, 1.432), (0.158, 1.458), (0.140, 1.476)), 0.0020, 0.52),
    Vein("chest", "front", ((0.052, 1.392), (0.082, 1.418), (0.116, 1.432), (0.150, 1.452)), 0.0013, 0.80, 4),
    Vein("lateral thoracic", "side", ((72, 1.14), (80, 1.20), (86, 1.27), (92, 1.33)), 0.0015, 0.78, 3),
    Vein("superficial epigastric", "front", (
        (0.034, 1.130), (0.046, 1.085), (0.052, 1.035), (0.066, 0.985), (0.074, 0.935)), 0.0018, 0.66, 4),
    Vein("superficial circumflex iliac", "front", ((0.118, 1.060), (0.108, 1.015), (0.092, 0.970), (0.080, 0.930)), 0.0015, 0.70, 3),
    Vein("great saphenous, thigh", "thigh", (
        (-72, 0.420), (-74, 0.340), (-66, 0.250), (-52, 0.160), (-38, 0.080), (-28, 0.020)), 0.0023, 0.46, 6),
    Vein("anterior accessory saphenous", "thigh", ((34, 0.360), (26, 0.290), (12, 0.210), (-6, 0.130), (-20, 0.070)), 0.0017, 0.62, 5),
    Vein("great saphenous, calf", "calf", (
        (306, 0.400), (298, 0.330), (288, 0.250), (280, 0.160), (276, 0.080), (278, 0.010)), 0.0022, 0.34, 6),
    Vein("small saphenous", "calf", ((166, 0.390), (176, 0.310), (184, 0.220), (182, 0.130), (180, 0.050)), 0.0019, 0.44, 5),
    Vein("side of the calf", "calf", ((74, 0.330), (88, 0.260), (108, 0.190), (124, 0.120), (140, 0.060)), 0.0016, 0.56, 4),
    Vein("arch of the foot", "foot", ((0.034, 0.112), (0.014, 0.120), (-0.008, 0.118), (-0.028, 0.108)), 0.0019, 0.12, 4),
    Vein("inner edge of the foot", "foot", ((-0.024, 0.112), (-0.032, 0.080), (-0.036, 0.045), (-0.034, 0.012)), 0.0020, 0.16, 2),
    Vein("outer edge of the foot", "foot", ((0.034, 0.112), (0.036, 0.075), (0.036, 0.035)), 0.0017, 0.22, 1),
    Vein("external jugular", "neck", ((62, 0.92), (55, 0.70), (46, 0.45), (40, 0.20), (38, 0.04)), 0.0022, 0.58),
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


def wandering(line, chance):
    """`line` in even steps, wandering off to either side as veins do."""
    steps = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(line, axis=0), axis=1))])
    fine = np.linspace(0.0, steps[-1], max(int(steps[-1] / SPACING), 4))
    places = CubicSpline(steps, line)(fine)
    ways = np.gradient(places, axis=0)
    ways /= np.maximum(np.linalg.norm(ways, axis=1, keepdims=True), 1e-9)
    amount, length = MEANDER
    noise = gaussian_filter1d(chance.normal(size=len(fine) + 400), length / SPACING / 2.0)[200:-200]
    noise *= amount / max(noise.std(), 1e-9) * smoothstep(0.0, 0.02, np.minimum(fine, steps[-1] - fine))
    return places + np.stack([-ways[:, 1], ways[:, 0]], axis=1) * np.clip(noise, -1.8 * amount, 1.8 * amount)[:, None], ways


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


def drawn_veins(charts, seed):
    """Points along the middle of every vein: where, which way it runs, how wide it is and how much it hides."""
    chance = np.random.default_rng(seed)
    found = []

    def add(chart, places, widths, hides):
        points = charts.on_skin(chart, places)
        known = np.isfinite(points).all(axis=1)
        if np.count_nonzero(known) < 4:
            return
        points = points[known]
        ways = np.gradient(gaussian_filter1d(points, 2.0, axis=0, mode="nearest"), axis=0)
        ways /= np.maximum(np.linalg.norm(ways, axis=1, keepdims=True), 1e-9)
        found.append(np.column_stack([points, ways, widths[known], np.full(len(points), hides)]))

    for vein in VEINS:
        places, ways = wandering(charts.drawn(vein), chance)
        share = np.linspace(0.0, 1.0, len(places))
        add(vein.chart, places, vein.width * (0.82 + 0.18 * share), vein.hides)
        count = (vein.branches + 1) // 2
        for branch in range(count):
            at = int((branch + chance.uniform(0.25, 0.75)) / count * (len(places) - 1))
            line, _ = wandering(branch_of(places, ways, at, 1.0 if branch % 2 else -1.0, chance), chance)
            width = vein.width * chance.uniform(0.6, 0.8)
            add(vein.chart, line, width * np.linspace(0.45, 1.0, len(line)), min(vein.hides + BRANCH_HIDES, 0.95))
    return np.concatenate(found)


def paint_veins(trained, faces, weights, names, places, sources, uvs, triangles):
    """The texture of the veins of the trained body `trained`, whose joints are at `places` by name: the way to the middle
    of the closest vein along the tangent and the bitangent, over `REACH` (red, green), the vein's width over `WIDEST`,
    which fades out beside it (blue), and how much it hides (alpha)."""
    normals = vertex_normals(trained, faces)
    of = lambda *starts: weights[:, [k for k, name in enumerate(names) if name.startswith(starts)]].sum(axis=1)
    parts = (of("upperarm", "lowerarm", "wrist", "finger", "metacarpal"), of("upperleg", "lowerleg", "foot"),
             of("wrist", "finger", "metacarpal"), of("foot", "toe"))
    veins = np.concatenate([
        drawn_veins(VeinCharts(trained, normals, places, *parts, side), seed) for side, seed in ((1.0, 11), (-1.0, 29))])
    tangent, bitangent = tangent_frames(trained, normals, sources, uvs, triangles)
    drawn, covered = rasterize(uvs, triangles, np.column_stack([trained[sources], tangent, bitangent]), TEXTURE_SIZE)
    texels = covered > 0
    points, ways = drawn[texels][:, :3], drawn[texels][:, 3:].reshape(-1, 2, 3)
    ways = ways / np.maximum(np.linalg.norm(ways, axis=2, keepdims=True), 1e-9)
    away, near = cKDTree(veins[:, :3]).query(points, k=24, distance_upper_bound=2.0 * REACH)
    known = near < len(veins)
    vein = veins[np.where(known, near, 0)]
    way = vein[..., :3] - points[:, None]
    way -= vein[..., 3:6] * (way * vein[..., 3:6]).sum(axis=2, keepdims=True)
    flat = np.einsum("tkc,tac->tka", way, ways)
    distance = np.where(known, np.linalg.norm(flat, axis=2) / np.maximum(vein[..., 6], 1e-6), np.inf)
    best = np.argmin(distance, axis=1)
    pick = np.arange(len(points)), best
    amount = np.where(np.isfinite(distance[pick]), 1.0 - smoothstep(*FADES, distance[pick]), 0.0)
    image = np.zeros((TEXTURE_SIZE, TEXTURE_SIZE, 4), dtype=np.float32)
    image[..., 3] = 1.0
    image[texels] = np.column_stack([
        flat[pick] / REACH * 0.5 + 0.5, vein[pick][:, 6] / WIDEST * amount, np.where(known[pick], vein[pick][:, 7], 1.0)])
    image[~texels, :2] = 0.5
    print(f"veins: {len(veins) * SPACING:.1f} m, over {np.count_nonzero(amount > 0.5) / np.count_nonzero(texels) * 100:.1f}% of the skin")
    return np.uint8(np.clip(np.round(image * [254.0, 254.0, 255.0, 255.0]), 0, 255))


def write_veins(image, path):
    Image.fromarray(image, "RGBA").save(path, optimize=True)
