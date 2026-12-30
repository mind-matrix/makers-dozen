"""Draws the veins under the skin as `skin_veins_0.png` and `skin_veins_1.png`, and lists them in `veins.mdca`.

The veins are the ones anatomy books name, drawn as lines on the same charts of the body as the muscles in `anatomy.py`,
with side branches, which have twigs of their own. No two people have the same ones: each texture holds them all as
another person might have them, with other bends and branches, and in the crook of the arm they join like the letter N
in the first and like an M in the second. `skin_lines.py` tells what a texel holds. The creator picks one of the two for
every limb and decides how wide each vein is and how readily it shows.
"""

import dataclasses

import numpy as np
from PIL import Image
from scipy.interpolate import LinearNDInterpolator
from scipy.ndimage import gaussian_filter1d
from scipy.spatial import cKDTree

from anatomy import Charts, vertex_normals
from container import ArrayWriter
from landmarks import smoothstep
from skin_lines import SPACING, SkinOnTexture, line_points, wandering
from skin_windows import Window, of_head

TEXTURE_SIZE = 1024
REACH = 0.010
"""How far from the middle of a vein the texture holds the way to it, in metres."""
HELD = 3.0
"""How far from its middle the texture holds a vein, in widths."""
LAYERS = ((11, 29), (47, 83))
"""The seeds of the veins on the left and on the right in each texture."""
BENDS = 0.0055
"""How far the places that a vein runs through lie from where the books have them, in metres."""
MEANDER = (0.0042, 0.042)
"""How far a vein wanders off its line, and over which length."""
PARTS = ("hand", "forearm", "upperArm", "shoulder", "chest", "belly", "thigh", "calf", "foot", "neck", "head")
"""The parts of the body that veins are listed by, in the order of `VeinNetwork::Part`."""
CALM = {"hand": 0.45, "foot": 0.6, "head": 0.5}
"""How much less veins bend and wander where bones and tendons keep them in place."""
SWELLS = 0.20
"""How much the width of a vein changes along it, where it narrows and at the bulges over its valves."""
SINKS = 0.045
"""Over which length a vein grows thinner to nothing where it does not join another but comes up from the depth."""
JOINS = 0.012
"""How close to another a vein has to end to join it."""
BRANCH_LENGTH = (0.030, 0.085)
BRANCH_ANGLE = (42.0, 72.0)
BRANCH_HIDES = 0.26
"""How much less readily a side branch shows than the vein it joins."""
BRANCH_WIDTH = 0.72
"""The width of the widest side branches, as a share of that of the vein they join."""
TWIGS = 1
"""How many smaller veins join each side branch, up to."""
TWIG_LENGTH = (0.018, 0.036)
TWIG_WIDTH = (0.62, 0.80)
"""The width of a twig, as a share of that of the branch it joins."""
WIDER = 1.32
"""How much wider veins are than the books have them, because the skin lies over them like a blanket."""
LINKS = (
    ("cephalic, forearm", "accessory cephalic", 2),
    ("cephalic, forearm", "median antebrachial", 3),
    ("median antebrachial", "basilic, forearm", 2),
    ("cephalic, upper arm", "over the biceps", 1),
    ("over the biceps", "basilic, upper arm", 1),
    ("great saphenous, thigh", "anterior accessory saphenous", 2),
    ("great saphenous, calf", "small saphenous", 2),
    ("small saphenous", "side of the calf", 2),
    ("dorsal metacarpal 1", "dorsal metacarpal 2", 1),
    ("dorsal metacarpal 3", "dorsal metacarpal 4", 1),
    ("superficial epigastric", "superficial circumflex iliac", 1),
)
"""The veins of the same chart that smaller ones connect, and how many do."""
LINK_LENGTH = (0.012, 0.075)
BRIDGES = (
    ("cephalic, wrist", "cephalic, forearm"),
    ("cephalic, forearm", "cephalic, upper arm"),
    ("basilic, forearm", "basilic, upper arm"),
    ("cephalic, upper arm", "groove of the shoulder"),
    ("great saphenous, calf", "great saphenous, thigh"),
)
"""The veins that run on into others which are drawn on other charts."""
INTO = (("median cubital", "basilic, upper arm"),)
"""The veins that end in the side of another."""
INTO_AFTER = 0.030
"""How far beyond the closest place of the other vein they join it, along the way its blood runs."""
LONGEST_BRIDGE = 0.17
BRIDGE_TAKES = 0.020
"""How much of the end of a vein gives way to the bridge to the next, so that it turns there and does not bend."""
KINDS = 3
"""How many veins of each name and side are listed: itself, and its branches in two halves."""


TEXEL = 0.00046
"""How large a texel of a texture of 2048 is on the face, in metres."""
FACE_MIDDLE = 1058.0
"""The row of such a texture that runs down the middle of the face."""
FACE_SIDES = (-1.0, 1.0)
"""Which way from the middle the left and the right half of the face lie there."""


@dataclasses.dataclass(frozen=True)
class Vein:
    """A line on a chart, as `anatomy.Belly` has its outline, that starts where the blood comes from. Its `width` is in
    metres from its middle to its edge, `hides` is from 0, for a vein that everyone shows, to 1, and `branches` is how
    many smaller ones join it. `layer` is the texture that alone has it, for one that only some people have."""

    name: str
    part: str
    chart: str
    line: tuple
    width: float
    hides: float
    branches: int = 0
    layer: int | None = None


VEINS = (
    Vein(
        "dorsal metacarpal 1",
        "hand",
        "hand",
        ((-0.016, 0.088), (-0.014, 0.068), (-0.020, 0.045), (-0.024, 0.020)),
        0.00137,
        0.06,
    ),
    Vein(
        "dorsal metacarpal 2",
        "hand",
        "hand",
        ((0.001, 0.090), (0.000, 0.070), (-0.006, 0.050), (-0.018, 0.034)),
        0.00144,
        0.03,
    ),
    Vein(
        "dorsal metacarpal 3",
        "hand",
        "hand",
        ((0.017, 0.084), (0.015, 0.066), (0.012, 0.046), (0.016, 0.022)),
        0.00151,
        0.02,
    ),
    Vein(
        "dorsal arch",
        "hand",
        "hand",
        ((-0.014, 0.060), (-0.002, 0.052), (0.013, 0.052), (0.024, 0.060)),
        0.00122,
        0.07,
        2,
    ),
    Vein(
        "dorsal metacarpal 4",
        "hand",
        "hand",
        ((0.028, 0.076), (0.025, 0.056), (0.020, 0.034), (0.018, 0.008)),
        0.0013,
        0.08,
    ),
    Vein("cephalic, wrist", "hand", "hand", ((-0.024, 0.024), (-0.024, 0.006), (-0.022, -0.012)), 0.00158, 0.10),
    Vein(
        "cephalic, forearm",
        "forearm",
        "forearm",
        ((52, 0.262), (34, 0.225), (12, 0.175), (-4, 0.120), (-12, 0.065), (-2, 0.018), (12, -0.020)),
        0.00166,
        0.18,
        8,
    ),
    Vein(
        "accessory cephalic",
        "forearm",
        "forearm",
        ((92, 0.215), (72, 0.170), (46, 0.120), (22, 0.070), (6, 0.020)),
        0.0013,
        0.30,
        5,
    ),
    Vein(
        "basilic, forearm",
        "forearm",
        "forearm",
        ((172, 0.250), (178, 0.200), (196, 0.140), (222, 0.085), (244, 0.030)),
        0.00151,
        0.26,
        6,
    ),
    Vein(
        "median antebrachial",
        "forearm",
        "forearm",
        ((-88, 0.235), (-76, 0.185), (-64, 0.130), (-58, 0.075), (-50, 0.040)),
        0.0013,
        0.24,
        6,
    ),
    Vein(
        "median cubital",
        "forearm",
        "forearm",
        ((-10, 0.058), (-30, 0.036), (-56, 0.012), (-84, -0.012)),
        0.00166,
        0.20,
        1,
        0,
    ),
    Vein(
        "median cephalic",
        "forearm",
        "forearm",
        ((-52, 0.046), (-34, 0.024), (-16, -0.004), (-6, -0.030)),
        0.00151,
        0.20,
        0,
        1,
    ),
    Vein(
        "median basilic",
        "forearm",
        "forearm",
        ((-52, 0.046), (-64, 0.022), (-80, -0.002), (-94, -0.028)),
        0.00166,
        0.19,
        1,
        1,
    ),
    Vein(
        "cephalic, upper arm",
        "upperArm",
        "upperArm",
        ((52, 0.272), (47, 0.225), (46, 0.170), (44, 0.120), (30, 0.070), (4, 0.020), (-18, -0.020)),
        0.00173,
        0.28,
        7,
    ),
    Vein(
        "over the biceps",
        "upperArm",
        "upperArm",
        ((30, 0.262), (10, 0.225), (-6, 0.180), (2, 0.135), (18, 0.095), (28, 0.062)),
        0.00137,
        0.42,
        5,
    ),
    Vein(
        "basilic, upper arm",
        "upperArm",
        "upperArm",
        ((-66, 0.270), (-78, 0.225), (-86, 0.175), (-92, 0.130)),
        0.00151,
        0.36,
        3,
    ),
    Vein("deltoid", "upperArm", "upperArm", ((84, 0.105), (62, 0.070), (40, 0.030), (16, -0.010)), 0.00101, 0.72, 4),
    Vein(
        "groove of the shoulder",
        "shoulder",
        "front",
        ((0.196, 1.402), (0.176, 1.432), (0.158, 1.458), (0.140, 1.476)),
        0.00144,
        0.52,
    ),
    Vein(
        "chest",
        "chest",
        "front",
        ((0.052, 1.392), (0.082, 1.418), (0.112, 1.436), (0.140, 1.450), (0.158, 1.459)),
        0.00104,
        0.76,
        6,
    ),
    Vein("lateral thoracic", "chest", "side", ((72, 1.14), (80, 1.20), (86, 1.27), (92, 1.33)), 0.00108, 0.78, 4),
    Vein(
        "superficial epigastric",
        "belly",
        "front",
        ((0.034, 1.130), (0.046, 1.085), (0.052, 1.035), (0.066, 0.985), (0.074, 0.935)),
        0.0013,
        0.66,
        5,
    ),
    Vein(
        "superficial circumflex iliac",
        "belly",
        "front",
        ((0.118, 1.060), (0.108, 1.015), (0.092, 0.970), (0.080, 0.930)),
        0.00108,
        0.70,
        4,
    ),
    Vein(
        "great saphenous, thigh",
        "thigh",
        "thigh",
        ((-72, 0.420), (-74, 0.340), (-66, 0.250), (-52, 0.160), (-38, 0.080), (-28, 0.020)),
        0.00166,
        0.46,
        8,
    ),
    Vein(
        "anterior accessory saphenous",
        "thigh",
        "thigh",
        ((34, 0.360), (26, 0.290), (12, 0.210), (-6, 0.130), (-20, 0.070)),
        0.00122,
        0.62,
        7,
    ),
    Vein(
        "great saphenous, calf",
        "calf",
        "calf",
        ((306, 0.400), (298, 0.330), (288, 0.250), (280, 0.160), (276, 0.080), (278, 0.010)),
        0.00158,
        0.34,
        8,
    ),
    Vein(
        "small saphenous",
        "calf",
        "calf",
        ((166, 0.390), (176, 0.310), (184, 0.220), (182, 0.130), (180, 0.050)),
        0.00137,
        0.44,
        6,
    ),
    Vein(
        "side of the calf",
        "calf",
        "calf",
        ((74, 0.330), (88, 0.260), (108, 0.190), (124, 0.120), (140, 0.060)),
        0.00115,
        0.56,
        6,
    ),
    Vein(
        "arch of the foot",
        "foot",
        "foot",
        ((0.034, 0.112), (0.014, 0.120), (-0.008, 0.118), (-0.028, 0.108)),
        0.00137,
        0.12,
        4,
    ),
    Vein(
        "inner edge of the foot",
        "foot",
        "foot",
        ((-0.024, 0.112), (-0.032, 0.080), (-0.036, 0.045), (-0.034, 0.012)),
        0.00144,
        0.16,
        2,
    ),
    Vein("outer edge of the foot", "foot", "foot", ((0.034, 0.112), (0.036, 0.075), (0.036, 0.035)), 0.00122, 0.22, 1),
    Vein(
        "temple",
        "head",
        "face",
        ((104, 1702), (118, 1690), (122, 1672), (134, 1656), (133, 1636), (146, 1614)),
        0.00100,
        0.44,
        2,
    ),
    Vein("forehead", "head", "face", ((12, 1668), (17, 1640), (13, 1612), (22, 1580), (20, 1548)), 0.00090, 0.66, 1),
    Vein(
        "external jugular", "neck", "neck", ((62, 0.92), (55, 0.70), (46, 0.45), (40, 0.20), (38, 0.04)), 0.00158, 0.58
    ),
)


class VeinCharts:
    """The charts of `anatomy.py` for one side, and those of the back of the hand, the foot and the neck."""

    def __init__(self, points, normals, joints, on_arms, on_legs, on_hands, on_feet, side):
        """The charts of the side `side`, 1 for the left and -1 for the right, without that of the face."""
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
        self.places["hand"] = (
            np.stack([off @ across, off @ along], axis=1),
            mine & (on_hands + on_arms > 0.5) & (facing @ back > 0.05) & (off @ along > -0.03),
        )
        ankle, toe = joints["foot.L"], joints["toe2-1.L"]
        ahead = (toe - ankle) * [1.0, 0.0, 1.0]
        ahead /= np.linalg.norm(ahead)
        off = own - ankle
        self.places["foot"] = (
            np.stack([off @ np.cross([0.0, 1.0, 0.0], ahead), off @ ahead], axis=1),
            mine & (on_feet > 0.5) & (facing[:, 1] > 0.1),
        )
        low, high = joints["neck01"], joints["head"]
        share = (own[:, 1] - low[1]) / (high[1] - low[1])
        middle = low[2] + share * (high[2] - low[2])
        turned = np.degrees(np.arctan2(own[:, 0], own[:, 2] - middle))
        outwards = facing[:, 0] * np.sin(np.radians(turned)) + facing[:, 2] * np.cos(np.radians(turned)) > 0.3
        self.places["neck"] = (
            np.stack([np.radians(turned) * 0.055, share * (high[1] - low[1])], axis=1),
            mine & outwards & (share > -0.25) & (share < 1.2) & (on_arms < 0.3),
        )
        self.neck = high[1] - low[1]

    def add_face(self, uvs, on_head, side):
        """The chart of the half of the face on `side`: in texels of a texture of 2048, right of the middle and down."""
        at = np.stack([(uvs[:, 1] * 2048.0 - FACE_MIDDLE) * side, uvs[:, 0] * 2048.0], axis=1)
        self.scales["face"] = TEXEL
        self.places["face"] = at * TEXEL, on_head & (np.abs(at[:, 0]) < 330.0) & (at[:, 1] > 1420.0)

    def drawn(self, vein):
        line = np.array(vein.line, dtype=float)
        if vein.chart == "face":
            return line * TEXEL
        return line * ([np.radians(1.0) * 0.055, self.neck] if vein.chart == "neck" else [self.scales[vein.chart], 1.0])

    def on_skin(self, chart, places):
        """The points of the skin at `places` of a chart; those off it are not numbers."""
        at, usable = self.places[chart]
        low, high = places.min(axis=0) - 0.05, places.max(axis=0) + 0.05
        near = usable & (at > low).all(axis=1) & (at < high).all(axis=1)
        if np.count_nonzero(near) < 4:
            return np.full((len(places), 3), np.nan)
        return LinearNDInterpolator(at[near], self.points[near])(places)


def branch_of(places, ways, at, side, chance, length=BRANCH_LENGTH):
    """A smaller vein that joins the one along `places` at the index `at`, from its `side`."""
    turn = np.radians(chance.uniform(*BRANCH_ANGLE)) * side
    back = -ways[at]
    heading = np.arctan2(back[1], back[0]) + turn
    steps = max(int(chance.uniform(*length) / 0.008), 3)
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


def swelling(count, chance):
    """How wide a vein is along its `count` points where it narrows and swells, 1 being usual."""
    along = np.arange(count) * SPACING
    waves = sum(np.sin(along * 6.28 / length + chance.uniform(0.0, 6.28)) for length in (0.013, 0.021, 0.034))
    return 1.0 + SWELLS * waves / 3.0


def link_between(first, second, chance):
    """A line from somewhere along `first` to where `second` is about as close as it gets, a little further on, or none
    when they are too far apart or touch. Both are places on one chart in the order in which blood runs through them."""
    start = first[int(chance.uniform(0.12, 0.80) * (len(first) - 1))]
    near = int(np.argmin(np.linalg.norm(second - start, axis=1)))
    end = second[min(near + int(chance.uniform(0.012, 0.040) / SPACING), len(second) - 1)]
    length = np.linalg.norm(end - start)
    if not LINK_LENGTH[0] < length < LINK_LENGTH[1]:
        return None
    across = np.array([start[1] - end[1], end[0] - start[0]])
    bows = chance.normal(0.0, 0.16, 2).clip(-0.3, 0.3)
    return np.array(
        [start, start + (end - start) * 0.33 + across * bows[0], start + (end - start) * 0.7 + across * bows[1], end]
    )


def bridge_between(first, second, skin, side_at=None):
    """The points on `skin`, a tree of many of its points, that lead from close to the end of the vein `first` to close
    to the start of `second`, or none when they are too far apart. Both are rows of points as `skin_lines.py` has them,
    and lose what lies beyond the bridge. With `side_at`, the bridge leads to that point of `second`, which keeps all of
    its own."""
    taken = int(BRIDGE_TAKES / SPACING)
    start, end = first[-taken].copy(), second[taken - 1 if side_at is None else side_at].copy()
    length = np.linalg.norm(end[:3] - start[:3])
    if not 2.0 * SPACING < length < LONGEST_BRIDGE:
        return None
    first[-taken + 1 :, 7] = 0.0
    if side_at is None:
        second[: taken - 1, 7] = 0.0
    along = np.linspace(0.0, 1.0, max(int(length * 1.1 / SPACING), 5))[:, None]
    pull = length * 0.9
    line = (
        start[:3] * (1.0 - along) ** 2 * (1.0 + 2.0 * along)
        + end[:3] * along**2 * (3.0 - 2.0 * along)
        + start[3:6] * pull * along * (1.0 - along) ** 2
        - end[3:6] * pull * along**2 * (1.0 - along)
    )
    _, near = skin.query(line, k=12)
    return gaussian_filter1d(skin.data[near].mean(axis=1), 3.0, axis=0, mode="nearest")


def drawn_veins(charts, layer, side, seed, skin):
    """The points of the veins of one side, as `skin_lines.py` has them. Their strengths are widths as shares. `skin` is
    a tree of many points of the skin."""
    chance = np.random.default_rng(seed)
    main, joining, lines, by_name = [], [], {}, {}

    def add(found, chart, places, width, shares, number):
        points = charts.on_skin(chart, places)
        known = np.isfinite(points).all(axis=1)
        if np.count_nonzero(known) > 3:
            shares = (shares * swelling(len(shares), chance)).clip(0.0, 1.0)
            found.append(line_points(points[known], width, shares[known], number))

    for index, vein in enumerate(VEINS):
        line = charts.drawn(vein)
        calm = CALM.get(vein.part, 1.0)
        meander = MEANDER[0] * calm, MEANDER[1]
        line[1:-1] += calm * chance.normal(0.0, BENDS, (len(line) - 2, 2)).clip(-1.6 * BENDS, 1.6 * BENDS)
        places, ways = wandering(line, chance, meander)
        is_here = vein.layer is None or vein.layer == layer
        if is_here:
            shares = 0.80 + 0.12 * np.linspace(0.0, 1.0, len(places))
            drawn = main if vein.layer is None else joining
            count = len(drawn)
            add(drawn, vein.chart, places, vein.width, shares, listed(index, side, 0))
            lines[vein.name] = places
            if len(drawn) > count:
                by_name[vein.name] = drawn[-1]
        count = (vein.branches + 1) // 2
        for branch in range(count):
            at = int((branch + chance.uniform(0.25, 0.75)) / count * (len(places) - 1))
            turn = 1.0 if (branch + layer) % 2 else -1.0
            line, flow = wandering(branch_of(places, ways, at, turn, chance), chance, meander)
            shares = chance.uniform(0.75, 1.0) * np.linspace(0.6, 1.0, len(line)) * rising(len(line))
            number = listed(index, side, 1 + branch % 2)
            twigs = []
            for twig in range(chance.integers(0, TWIGS + 1)):
                start = int(chance.uniform(0.25, 0.9) * (len(line) - 1))
                thin, _ = wandering(
                    branch_of(line, flow, start, 1.0 if twig % 2 else -1.0, chance, TWIG_LENGTH), chance, meander
                )
                twigs.append((thin, shares[start] * chance.uniform(*TWIG_WIDTH) * np.linspace(0.7, 1.0, len(thin))))
            if is_here:
                for drawn, widths in [(line, shares), *twigs]:
                    add(joining, vein.chart, drawn, vein.width * BRANCH_WIDTH, widths, number)
    for vein in main:
        others = cKDTree(np.concatenate([other[:, :3] for other in main if other is not vein]))
        starts, ends = others.query(vein[[0, -1], :3])[0] < JOINS
        starts |= any(by_name[second] is vein for _, second in BRIDGES)
        ends |= any(by_name.get(first) is vein for first, _ in BRIDGES + INTO)
        vein[:, 7] *= (1.0 if starts else rising(len(vein))) * (1.0 if ends else rising(len(vein))[::-1])
    numbers = {vein.name: index for index, vein in enumerate(VEINS)}
    for first, second, count in LINKS:
        for turn in range(count):
            line = link_between(lines[first], lines[second], chance)
            if line is not None:
                vein = VEINS[numbers[first]]
                places, _ = wandering(line, chance, MEANDER)
                shares = np.full(len(places), chance.uniform(0.7, 1.0))
                add(
                    joining,
                    vein.chart,
                    places,
                    vein.width * BRANCH_WIDTH,
                    shares,
                    listed(numbers[first], side, 1 + turn % 2),
                )
    for first, second in BRIDGES:
        points = bridge_between(by_name[first], by_name[second], skin)
        if points is not None:
            shares = np.full(len(points), 0.88)
            width = (by_name[first][-1, 6] + by_name[second][0, 6]) / 2.0
            joining.append(line_points(points, width, shares, listed(numbers[first], side, 0)))
    for first, second in INTO:
        if first in by_name:
            end, other = by_name[first], by_name[second]
            nearest = int(np.argmin(np.linalg.norm(other[:, :3] - end[-1, :3], axis=1)))
            points = bridge_between(end, other, skin, min(nearest + int(INTO_AFTER / SPACING), len(other) - 1))
            if points is not None:
                shares = np.full(len(points), 0.88)
                joining.append(line_points(points, end[-1, 6], shares, listed(numbers[first], side, 0)))
    return np.concatenate(main + joining)


def paint_veins(trained, faces, weights, names, places, sources, uvs, triangles):
    """The textures of the veins of the trained body `trained`, whose joints are at `places` by name."""
    normals = vertex_normals(trained, faces)

    def of(*starts):
        """How much of each point follows the joints whose names start so."""
        return weights[:, [k for k, name in enumerate(names) if name.startswith(starts)]].sum(axis=1)

    parts = (
        of("upperarm", "lowerarm", "wrist", "finger", "metacarpal"),
        of("upperleg", "lowerleg", "foot"),
        of("wrist", "finger", "metacarpal"),
        of("foot", "toe"),
    )
    skin = SkinOnTexture(trained, normals, sources, uvs, triangles, Window("skin", uvs, triangles), TEXTURE_SIZE)
    at, on_head = np.zeros((len(trained), 2)), np.zeros(len(trained), dtype=bool)
    at[sources], on_head[sources] = uvs, of_head(uvs, triangles)
    tree = cKDTree(skin.points)
    images = []
    for layer, seeds in enumerate(LAYERS):
        veins = []
        for side, seed in enumerate(seeds):
            charts = VeinCharts(trained, normals, places, *parts, 1.0 - 2.0 * side)
            charts.add_face(at, on_head, FACE_SIDES[side])
            veins.append(drawn_veins(charts, layer, side, seed, tree))
        veins = np.concatenate(veins)
        image, share = skin.paint(veins, REACH, HELD)
        print(f"veins {layer}: {len(veins) * SPACING:.1f} m, over {share * 100:.1f}% of the skin")
        images.append(image)
    return images


def write_veins(images, folder):
    for layer, image in enumerate(images):
        Image.fromarray(image, "RGBA").save(folder / f"skin_veins_{layer}.png", optimize=True)
    rows = [
        (
            PARTS.index(vein.part),
            side,
            kind,
            0 if vein.layer is None else 1 + vein.layer,
            vein.width * WIDER * (BRANCH_WIDTH if kind else 1.0),
            min(vein.hides + (BRANCH_HIDES if kind else 0.0), 0.95),
        )
        for vein in VEINS
        for side in range(2)
        for kind in range(KINDS)
    ]
    parts, sides, kinds, layers, widths, hides = (np.array(column) for column in zip(*rows))
    writer = ArrayWriter()
    writer.add("parts", parts.astype(np.uint8))
    writer.add("sides", sides.astype(np.uint8))
    writer.add("branches", kinds.astype(np.uint8))
    writer.add("layers", layers.astype(np.uint8))
    writer.add("widths", widths.astype(np.float32))
    writer.add("hides", hides.astype(np.float32))
    writer.write(folder / "veins.mdca")
