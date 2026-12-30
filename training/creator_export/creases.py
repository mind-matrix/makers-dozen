"""Draws the creases of the skin as `skin_lines.png` and `face_lines.png`, and lists them in `creases.mdca`.

Everyone has some of them: the folds of the upper lids, those over the joints of the fingers and in the palms. Others
come with the years, each kind at its own age: first the bands around the neck and the lines beside the eyes and the
nose, then those of the forehead, around the mouth, over elbows and knees and in the belly. The tendons on the back of
the hand and the folds of loose skin are lines too. A texture holds the way to the closest line and its number, and
`creases.mdca` lists by number how wide and how deep the line gets, and between which ages.
"""

import dataclasses

import numpy as np
from PIL import Image
from scipy.interpolate import LinearNDInterpolator

from container import ArrayWriter
from landmarks import smoothstep
from skin_lines import SkinOnTexture, level_points, line_points, wandering
from veins import VeinCharts

SIZE = 1024
REACH = {"skin": 0.006, "face": 0.003}
"""How far from the middle of a line each texture holds the way to it, in metres."""
HELD = 6.0
"""How far from its middle a texture holds a line, in widths."""
TEXEL = 0.00046
"""How large a texel of a texture of 2048 is on the face, in metres. Lines on the face are given in such texels."""
FACE_MIDDLE = 1058.0
FACE_SPACING = 0.0005
EYES_AT = 1716.0
"""The column of the texture that runs through the corners of the eyes."""
SEEDS = {"L": 5, "R": 6}


@dataclasses.dataclass(frozen=True)
class Crease:
    """A kind of line. Its `width` and `depth` are in millimetres, and a line that stands out has a negative depth. It
    starts to show at the first of `years` and is as deep as it gets at the second. `wrinkle` tells how much it depends
    on how readily the person wrinkles, and `lean` how much on how little fat lies under the skin."""

    name: str
    width: float
    depth: float
    years: tuple = (0.0, 0.0)
    wrinkle: float = 1.0
    lean: float = 0.0
    numbers: int = 6
    """How many numbers its lines take turns with, so that no two close ones have the same."""


KINDS = (
    Crease("fold of the upper lid", 0.55, 0.42, wrinkle=0.0, numbers=2),
    Crease("folds of the lids", 0.32, 0.13, (18, 60), 0.8),
    Crease("under the eye", 0.95, 0.30, (24, 75), 0.7, numbers=2),
    Crease("beside the eye", 0.46, 0.34, (30, 68)),
    Crease("forehead", 0.62, 0.42, (30, 72)),
    Crease("between the brows", 0.95, 0.42, (36, 72), numbers=2),
    Crease("root of the nose", 0.80, 0.24, (45, 78), numbers=2),
    Crease("nose to mouth", 1.10, 0.62, (22, 74), 0.7, numbers=2),
    Crease("below the mouth", 0.90, 0.52, (44, 80), numbers=2),
    Crease("chin", 1.30, 0.30, wrinkle=0.0, numbers=2),
    Crease("lips", 0.34, 0.22, (46, 80), numbers=8),
    Crease("cheek", 0.55, 0.32, (52, 84), numbers=8),
    Crease("before the ear", 0.50, 0.30, (46, 80), numbers=4),
    Crease("neck", 0.70, 0.40, (20, 78), 0.8, numbers=8),
    Crease("nape", 0.75, 0.42, (42, 80), numbers=8),
    Crease("knuckles", 0.42, 0.26, (0, 78), 0.35, numbers=8),
    Crease("knuckles, everyone", 0.42, 0.20, wrinkle=0.0, numbers=8),
    Crease("fingers, inside", 0.50, 0.28, wrinkle=0.0, numbers=8),
    Crease("wrist", 0.45, 0.24, wrinkle=0.0, numbers=4),
    Crease("palm", 0.62, 0.38, wrinkle=0.0, numbers=4),
    Crease("tendons of the hand", 2.10, -0.72, (0, 80), 0.0, 1.0, numbers=8),
    Crease("back of the hand", 0.42, 0.22, (48, 82), numbers=8),
    Crease("elbow", 0.75, 0.40, (0, 78), 0.5, numbers=8),
    Crease("crook of the arm", 0.60, 0.26, wrinkle=0.2, numbers=4),
    Crease("loose skin of the arm", 1.50, 0.50, (58, 86), 0.7, 0.3, numbers=8),
    Crease("armpit", 1.00, 0.55, (46, 82), 0.7, numbers=6),
    Crease("chest", 0.70, 0.30, (46, 80), numbers=6),
    Crease("belly", 1.10, 0.55, (46, 84), 0.6, numbers=6),
    Crease("knee", 0.90, 0.46, (0, 80), 0.5, numbers=8),
    Crease("back of the knee", 0.60, 0.26, wrinkle=0.2, numbers=4),
    Crease("above the knee", 1.60, 0.60, (55, 86), 0.7, 0.2, numbers=6),
    Crease("ankle", 0.70, 0.34, (0, 78), 0.4, numbers=6),
)
FIRST_NUMBERS = dict(zip((kind.name for kind in KINDS), np.cumsum([1] + [kind.numbers for kind in KINDS])))
BY_NAME = {kind.name: kind for kind in KINDS}


def tapered(count, ends=(0.3, 0.3), least=0.0):
    """How strong a line is along its `count` points: from `least` at both ends, over these shares of it, to 1."""
    along = np.linspace(0.0, 1.0, count)
    grown = smoothstep(0.0, max(ends[0], 1e-6), along) * smoothstep(0.0, max(ends[1], 1e-6), 1.0 - along)
    return least + (1.0 - least) * grown


class Sketch:
    """Collects the points of lines."""

    def __init__(self):
        self.lines = []
        self.drawn = dict.fromkeys(BY_NAME, 0)

    def number(self, kind):
        number = FIRST_NUMBERS[kind] + self.drawn[kind] % BY_NAME[kind].numbers
        self.drawn[kind] += 1
        return number

    def add(self, kind, points, strength):
        known = np.isfinite(points).all(axis=1)
        if np.count_nonzero(known) > 3:
            width = BY_NAME[kind].width * 1e-3
            self.lines.append(line_points(points[known], width, strength[known], self.number(kind)))

    def add_level(self, kind, points, faces, field, strength):
        self.lines.append(level_points(points, faces, field, BY_NAME[kind].width * 1e-3, strength, self.number(kind)))

    def points(self):
        return np.concatenate(self.lines)


class FaceChart:
    """Turns lines on the face, given in texels right of its middle and in columns of the texture, into skin."""

    def __init__(self, points, sources, uvs, on_head):
        at = np.stack([uvs[:, 1] * 2048.0 - FACE_MIDDLE, uvs[:, 0] * 2048.0], axis=1)
        near = on_head & (np.abs(at[:, 0]) < 330.0) & (at[:, 1] > 1420.0)
        self.skin = LinearNDInterpolator(at[near] * TEXEL, points[sources[near]])

    def draw(self, sketch, kind, line, chance, strength=1.0, ends=(0.3, 0.3), meander=(0.0004, 0.006)):
        places, _ = wandering(np.array(line, dtype=float) * TEXEL, chance, meander, FACE_SPACING)
        sketch.add(kind, self.skin(places), tapered(len(places), ends) * strength)


def broken(chance, line, pieces, gap):
    """`line` in up to `pieces` parts with gaps between them, as long shallow wrinkles are."""
    line = np.array(line, dtype=float)
    cuts = np.sort(chance.uniform(0.15, 0.85, pieces - 1)) if pieces > 1 else np.empty(0)
    edges = np.concatenate([[0.0], cuts, [1.0]])
    along = np.linspace(0.0, 1.0, len(line))
    for low, high in zip(edges[:-1], edges[1:]):
        if high - low > 0.12:
            at = np.linspace(low + gap * (low > 0.0), high - gap * (high < 1.0) * -0.4, 6)
            yield np.stack([np.interp(at, along, line[:, k]) for k in range(2)], axis=1)


def draw_face(sketch, chart, chance):
    """The lines of the face. A line that is given for one side is drawn on both, never quite alike."""

    def jitter(spread):
        return chance.normal(0.0, spread)

    def both(kind, line, strength=1.0, spread=1.2, **look):
        for side in (1.0, -1.0):
            moved = np.array(line, dtype=float) + chance.normal(0.0, spread, (len(line), 2)).clip(
                -2 * spread, 2 * spread
            )
            chart.draw(sketch, kind, moved * [side, 1.0], chance, strength * chance.uniform(0.8, 1.0), **look)

    calm = dict(meander=(0.00012, 0.012))
    both(
        "fold of the upper lid",
        ((43, 1709), (50, 1699), (60, 1694), (72, 1693), (84, 1697), (94, 1707), (100, 1716)),
        spread=0.0,
        ends=(0.25, 0.35),
        **calm,
    )
    for row, (rise, strength) in enumerate(((4.0, 0.9), (7.5, 0.7), (11.5, 0.8), (16.0, 0.6))):
        both(
            "folds of the lids",
            (
                (44 + row, 1724 + rise * 0.6),
                (56, 1729 + rise),
                (70, 1732 + rise),
                (84, 1728 + rise),
                (96 + row, 1720 + rise * 0.6),
            ),
            strength,
            0.5,
        )
    for rise, strength in ((4.0, 0.5), (8.0, 0.45)):
        both(
            "folds of the lids",
            ((50, 1705), (62, 1699 + rise * 0.4), (76, 1698 + rise * 0.4), (90, 1706)),
            strength,
            0.4,
        )
    both("under the eye", ((38, 1722), (42, 1736), (54, 1750), (72, 1757), (88, 1752)), 0.9, 1.5, ends=(0.2, 0.5))
    fan = ((1684, 1.0), (1695, 0.8), (1705, 1.0), (1716, 0.9), (1727, 1.0), (1739, 0.8), (1752, 0.7))
    for ends_at, strength in fan:
        start = 1716 + (ends_at - 1716) * 0.28
        length = chance.uniform(26, 44)
        both(
            "beside the eye",
            (
                (102 + abs(ends_at - 1716) * 0.05, start),
                (102 + length * 0.4, start + (ends_at - start) * 0.45),
                (102 + length, ends_at),
            ),
            strength,
            1.6,
            ends=(0.15, 0.6),
        )
    for row, at in enumerate((1502, 1522, 1543, 1563, 1584, 1604, 1622)):
        half = 104 - abs(row - 3) * 6
        across = np.linspace(-half, half, 13)
        arch = (1.5 + row * 0.9) * np.cos((across + jitter(9.0)) / half * np.pi * 1.7) + across * jitter(0.03)
        line = np.stack([across, at + arch + chance.normal(0.0, 1.1, len(across))], axis=1)
        for piece in broken(chance, line, chance.integers(1, 4), 0.03):
            chart.draw(sketch, "forehead", piece, chance, chance.uniform(0.45, 1.0), (0.25, 0.25), (0.0006, 0.009))
    both(
        "between the brows",
        ((8, 1636), (10, 1645), (12, 1655), (12, 1664), (9, 1674)),
        1.0,
        1.4,
        ends=(0.5, 0.5),
        meander=(0.0005, 0.006),
    )
    for at, half, strength in ((1693, 14, 1.0), (1700, 9, 0.6)):
        across = np.linspace(-half, half, 9) + jitter(1.5)
        line = np.stack([across, at + 1.6 * np.cos(across / half * 1.6) + across * jitter(0.05)], axis=1)
        chart.draw(sketch, "root of the nose", line, chance, strength, (0.45, 0.45), (0.0005, 0.004))
    both(
        "nose to mouth",
        ((35, 1784), (42, 1796), (50, 1812), (57, 1830), (61, 1849), (61, 1866)),
        1.0,
        0.8,
        ends=(0.2, 0.4),
        **calm,
    )
    both("below the mouth", ((51, 1868), (56, 1882), (58, 1900), (55, 1920)), 1.0, 1.2, ends=(0.25, 0.5))
    chart.draw(
        sketch, "chin", ((-34, 1913), (-18, 1906), (0, 1904), (18, 1906), (34, 1913)), chance, 1.0, (0.4, 0.4), **calm
    )
    for across in np.arange(-38.0, 38.1, 6.3):
        off = abs(across) / 40.0
        top, lean = 1838.0 + 8.0 * off**2, across * 0.05
        chart.draw(
            sketch,
            "lips",
            (
                (across + lean * 3 + jitter(0.7), top - chance.uniform(11, 21)),
                (across + lean + jitter(0.5), top - 8),
                (across, top + 1),
            ),
            chance,
            chance.uniform(0.5, 1.0),
            (0.5, 0.15),
        )
        if abs(across) < 34.0:
            chart.draw(
                sketch,
                "lips",
                (
                    (across * 0.96, 1893 - 10.0 * off**2),
                    (across + jitter(0.6), 1903 - 8.0 * off**2),
                    (across + lean * 2, 1909 - 6.0 * off**2),
                ),
                chance,
                chance.uniform(0.3, 0.7),
                (0.2, 0.5),
            )
    for start in (
        (78, 1762),
        (92, 1768),
        (106, 1778),
        (76, 1806),
        (90, 1812),
        (104, 1820),
        (74, 1852),
        (88, 1858),
        (104, 1862),
        (120, 1850),
        (120, 1800),
    ):
        length, bow = chance.uniform(28, 48), chance.uniform(3, 8)
        both(
            "cheek",
            (start, (start[0] + bow, start[1] + length * 0.5), (start[0] + bow * 0.4, start[1] + length)),
            chance.uniform(0.5, 1.0),
            3.0,
            ends=(0.4, 0.4),
            meander=(0.0009, 0.008),
        )
    for across, low, high in ((243, 1712, 1790), (234, 1722, 1802), (224, 1735, 1800)):
        both(
            "before the ear",
            ((across, low), (across - 3, (low + high) / 2), (across - 1, high)),
            chance.uniform(0.6, 1.0),
            1.5,
        )
    for row, at in enumerate((1972, 1986, 1999, 2010, 2021)):
        half = 170 - 14 * (row % 2)
        across = np.linspace(-half, half, 15)
        line = np.stack([across, at + 5.0 * np.cos(across / 60.0) + jitter(2.0)], axis=1)
        for piece in broken(chance, line, 1 + row % 3, 0.02):
            chart.draw(sketch, "neck", piece, chance, (1.0, 0.6, 1.0, 0.55, 0.8)[row], (0.2, 0.2), (0.0008, 0.014))


class Limbs:
    """The skin of one side, for lines that run around a joint."""

    def __init__(self, points, faces, weights, names, joints, side):
        self.points, self.faces, self.joints, self.end = points, faces, joints, side
        self.weights, self.names = weights, names
        self.mine = np.sign(points[:, 0]) == (1.0 if side == "L" else -1.0)

    def of(self, *starts):
        columns = [
            k
            for k, name in enumerate(self.names[: self.weights.shape[1]])
            if name.startswith(starts) and name.endswith("." + self.end)
        ]
        return self.weights[:, columns].sum(axis=1)

    def joint(self, name):
        return self.joints[f"{name}.{self.end}"]

    def around(
        self,
        sketch,
        chance,
        kind,
        middle,
        axis,
        facing,
        offsets,
        on,
        half=75.0,
        wobble=0.0005,
        reach=0.05,
        strength=1.0,
        slant=0.0,
    ):
        """Lines around a limb where planes across its `axis` cut it, `offsets` metres from `middle`, on the side that
        faces `facing`, `half` degrees to both sides. `on` tells which skin belongs to it."""
        axis = axis / np.linalg.norm(axis)
        facing = facing - axis * (facing @ axis)
        facing /= np.linalg.norm(facing)
        beside = np.cross(axis, facing)
        off = self.points - middle
        turned = np.degrees(np.arctan2(off @ beside, off @ facing))
        across = np.linalg.norm(off - np.outer(off @ axis, axis), axis=1)
        for offset in offsets:
            waves = sum(
                np.sin(np.radians(turned) * k * 90.0 / half + chance.uniform(0.0, 6.28)) / k for k in (2, 3, 5, 8)
            )
            field = off @ axis - offset + wobble * waves + slant * np.abs(turned) / 90.0
            wide = half * chance.uniform(0.75, 1.0)
            shown = (1.0 - smoothstep(wide * 0.55, wide, np.abs(turned + chance.normal(0.0, half * 0.08)))) * (
                across < reach
            )
            sketch.add_level(kind, self.points, self.faces, field, shown * on * strength * chance.uniform(0.7, 1.0))


def draw_hand(sketch, limbs, chance):
    wrist, middle = limbs.joint("wrist"), limbs.joint("finger3-1")
    along = middle - wrist
    across = limbs.joint("finger5-1") - limbs.joint("finger2-1")
    back = np.cross(along, across)
    side = 1.0 if limbs.end == "L" else -1.0
    back *= np.sign(back @ [0.6 * side, 0.8, 0.0])
    back /= np.linalg.norm(back)
    for finger in range(1, 6):
        places = [limbs.joint(f"finger{finger}-{k}") for k in (1, 2, 3)]
        tip = places[2] + (places[2] - places[1]) * 0.9
        for bone, (before, at, after) in enumerate(zip([wrist] + places[:-1], places, places[1:] + [tip])):
            near = (
                limbs.of(f"finger{finger}-{bone + 1}")
                + limbs.of(f"finger{finger}-{bone}")
                + (limbs.of("metacarpal", "wrist") if bone == 0 else 0.0)
            )
            on = smoothstep(0.5, 0.8, near)
            axis = after - before
            if bone == 0 and finger > 1:
                limbs.around(
                    sketch, chance, "knuckles", at, axis, back, (-0.003, 0.001, 0.005), on, 50.0, 0.0008, 0.02, 0.6
                )
                continue
            thumb = (
                np.cross(np.cross(axis, back), axis) if finger > 1 else across * -1.0 + back * np.linalg.norm(across)
            )
            spread = (-0.0048, -0.0028, -0.0010, 0.0010, 0.0030, 0.0050) if bone < 2 else (-0.0022, -0.0004, 0.0014)
            limbs.around(sketch, chance, "knuckles", at, axis, thumb, spread[::2], on, 80.0, 0.0004, 0.02, 1.0)
            limbs.around(
                sketch, chance, "knuckles, everyone", at, axis, thumb, spread[1::2], on, 74.0, 0.0004, 0.02, 1.0
            )
            limbs.around(
                sketch,
                chance,
                "fingers, inside",
                at,
                axis,
                -thumb,
                (-0.0008, 0.0012) if bone == 1 else (0.0,),
                on,
                100.0,
                0.00025,
                0.02,
                1.0,
            )
        if finger > 1:
            start = wrist + across / np.linalg.norm(across) * (finger - 3.4) * 0.0042 + along * 0.10
            end = places[0]
            line = start + (end - start) * np.linspace(0.0, 1.0, 60)[:, None]
            skin = limbs.points[
                (limbs.of("wrist", "metacarpal", "finger", "lowerarm02") > 0.5)
                & (((limbs.points - wrist) @ back) > -0.004)
            ]
            on_skin = dropped(line, back, skin)
            sketch.add("tendons of the hand", on_skin, tapered(60, (0.45, 0.22)) * (1.0, 0.95, 0.85, 0.7)[finger - 2])
    hand = smoothstep(0.4, 0.7, limbs.of("wrist", "metacarpal", "lowerarm02"))
    limbs.around(sketch, chance, "wrist", wrist, along, -back, (-0.007, -0.0015, 0.003), hand, 85.0, 0.0005, 0.04)
    limbs.around(
        sketch,
        chance,
        "back of the hand",
        wrist,
        along,
        back,
        np.linspace(-0.012, 0.066, 11),
        hand,
        70.0,
        0.0016,
        0.05,
        0.9,
    )
    palm = {
        "heart": ((0.040, 0.070), (0.020, 0.066), (0.000, 0.070), (-0.016, 0.082)),
        "head": ((-0.032, 0.056), (-0.012, 0.055), (0.010, 0.047), (0.030, 0.034)),
        "life": ((-0.032, 0.058), (-0.014, 0.050), (-0.004, 0.030), (-0.006, 0.008)),
    }
    unit_along, unit_across = along / np.linalg.norm(along), across / np.linalg.norm(across)
    inside = limbs.points[(limbs.of("wrist", "metacarpal", "finger") > 0.5) & (((limbs.points - wrist) @ back) < 0.004)]
    for line in palm.values():
        flat, _ = wandering(np.array(line), chance, (0.0006, 0.012))
        placed = wrist + unit_across * flat[:, :1] + unit_along * flat[:, 1:]
        sketch.add("palm", dropped(placed, -back, inside), tapered(len(flat), (0.12, 0.35)))


def dropped(line, facing, skin):
    """The points of `skin` that lie over `line` when it is seen along `facing`, evened out."""
    first = np.cross(facing, [0.37, 0.61, 0.70])
    first /= np.linalg.norm(first)
    second = np.cross(facing, first)
    flat = np.stack([skin @ first, skin @ second], axis=1)
    return LinearNDInterpolator(flat, skin)(np.stack([line @ first, line @ second], axis=1))


def draw_side(sketch, limbs, charts, chance, everywhere):
    draw_hand(sketch, limbs, chance)
    arm = smoothstep(0.5, 0.8, limbs.of("upperarm", "lowerarm"))
    shoulder, elbow, wrist = (limbs.joint(name) for name in ("upperarm01", "lowerarm01", "wrist"))
    axis = wrist - shoulder
    behind = np.array([0.0, -0.25, -1.0])
    limbs.around(sketch, chance, "elbow", elbow, axis, behind, np.linspace(-0.024, 0.026, 11), arm, 62.0, 0.0016, 0.09)
    limbs.around(
        sketch, chance, "crook of the arm", elbow, axis, -behind, (-0.003, 0.004), arm, 75.0, 0.0012, 0.09, 0.9
    )
    limbs.around(
        sketch,
        chance,
        "loose skin of the arm",
        (shoulder + elbow) / 2,
        axis,
        np.array([0.0, -1.0, -0.35]),
        np.linspace(-0.09, 0.10, 12),
        arm,
        80.0,
        0.0040,
        0.09,
        0.9,
    )
    leg = smoothstep(0.5, 0.8, limbs.of("upperleg", "lowerleg", "foot"))
    hip, knee, ankle = (limbs.joint(name) for name in ("upperleg01", "lowerleg01", "foot"))
    ahead = np.array([0.0, 0.0, 1.0])
    limbs.around(
        sketch,
        chance,
        "knee",
        knee,
        ankle - hip,
        ahead,
        np.linspace(-0.040, 0.034, 10),
        leg,
        58.0,
        0.0024,
        0.12,
        0.9,
        -0.012,
    )
    limbs.around(
        sketch, chance, "back of the knee", knee, ankle - hip, -ahead, (-0.006, 0.008), leg, 70.0, 0.0016, 0.12, 0.9
    )
    limbs.around(
        sketch,
        chance,
        "above the knee",
        knee,
        ankle - hip,
        ahead,
        np.linspace(-0.125, -0.055, 6),
        leg,
        80.0,
        0.0060,
        0.12,
        0.9,
        -0.022,
    )
    limbs.around(
        sketch,
        chance,
        "ankle",
        ankle,
        np.array([0.0, -1.0, 0.45]),
        np.array([0.0, 0.4, 1.0]),
        np.linspace(-0.012, 0.012, 5),
        leg,
        75.0,
        0.0010,
        0.08,
    )

    def on_front(kind, line, strength=1.0, spread=0.004, meander=(0.0012, 0.016), ends=(0.3, 0.3)):
        moved = np.array(line, dtype=float) + chance.normal(0.0, spread, (len(line), 2))
        places, _ = wandering(moved, chance, meander)
        sketch.add(kind, charts.on_skin("front", places), tapered(len(places), ends) * strength)

    for row in range(5):
        on_front(
            "armpit",
            (
                (0.150 + row * 0.006, 1.395 - row * 0.012),
                (0.166 + row * 0.004, 1.365 - row * 0.013),
                (0.176 + row * 0.002, 1.330 - row * 0.012),
            ),
            chance.uniform(0.6, 1.0),
        )
    for row in range(6):
        on_front(
            "chest",
            (
                (0.012 + row * 0.010, 1.300 + row * 0.012),
                (0.016 + row * 0.013, 1.345 + row * 0.012),
                (0.022 + row * 0.020, 1.400 + row * 0.006),
            ),
            chance.uniform(0.5, 1.0),
        )


def draw_trunk(sketch, points, faces, on_trunk, joints, chance):
    """The lines that go all the way across the body."""
    x, y, z = points.T
    ahead = smoothstep(0.0, 0.05, z - joints["spine03"][2])
    for at, strength in ((1.165, 0.7), (1.125, 0.9), (1.082, 1.0), (1.046, 0.7), (1.010, 0.9)):
        waves = sum(np.sin(x * k * 14.0 + chance.uniform(0.0, 6.28)) / k for k in (1, 2, 3, 5))
        reach = chance.uniform(0.10, 0.15)
        shown = (1.0 - smoothstep(reach * 0.5, reach, np.abs(x + chance.normal(0.0, 0.015)))) * ahead * on_trunk
        sketch.add_level("belly", points, faces, y - at + 0.004 * waves - x**2 * 0.6, shown * strength)
    behind = smoothstep(0.0, 0.03, joints["neck01"][2] + 0.005 - z)
    for at, strength in zip(np.linspace(-0.012, 0.050, 7), (0.7, 0.9, 1.0, 0.8, 1.0, 0.8, 0.7)):
        waves = sum(np.sin(x * k * 30.0 + chance.uniform(0.0, 6.28)) / k for k in (1, 2, 3, 5))
        slanted = np.abs(x) * chance.uniform(-0.25, 0.25)
        shown = (1.0 - smoothstep(0.03, 0.06, np.abs(x + chance.normal(0.0, 0.008)))) * behind
        sketch.add_level(
            "nape", points, faces, y - joints["neck01"][1] - at + 0.0022 * waves + slanted, shown * strength
        )


def draw_creases(points, normals, faces, weights, names, joints, sources, uvs, head):
    """The points of all lines of the body with the vertices `points` and `joints` by name."""
    sketch = Sketch()

    def of(*starts):
        """How much of each point follows the joints whose names start so."""
        joined = [k for k, name in enumerate(names[: weights.shape[1]]) if name.startswith(starts)]
        return weights[:, joined].sum(axis=1)

    parts = (
        of("upperarm", "lowerarm", "wrist", "finger", "metacarpal"),
        of("upperleg", "lowerleg", "foot"),
        of("wrist", "finger", "metacarpal"),
        of("foot", "toe"),
    )
    draw_face(sketch, FaceChart(points, sources, uvs, head), np.random.default_rng(41))
    draw_trunk(
        sketch,
        points,
        faces,
        np.clip(1.0 - parts[0] * 2.0 - np.maximum(parts[1] - 0.5, 0.0) * 2.0, 0.0, 1.0),
        joints,
        np.random.default_rng(43),
    )
    for end, seed in SEEDS.items():
        charts = VeinCharts(points, normals, joints, *parts, 1.0 if end == "L" else -1.0)
        draw_side(sketch, Limbs(points, faces, weights, names, joints, end), charts, np.random.default_rng(seed), parts)
    return sketch.points()


def paint_creases(points, normals, faces, weights, names, joints, sources, uvs, triangles, windows, head):
    """The texture of the creases for each of `windows`."""
    lines = draw_creases(points, normals, faces, weights, names, joints, sources, uvs, head)
    images = {}
    for window in windows:
        skin = SkinOnTexture(points, normals, sources, uvs, triangles, window, SIZE)
        images[window.name], share = skin.paint(lines, REACH[window.name], HELD)
        print(f"creases on {window.name}: {len(lines)} points, over {share * 100:.1f}% of the skin")
    return images


def write_creases(images, folder):
    for name, image in images.items():
        Image.fromarray(image, "RGBA").save(folder / f"{name}_lines.png", optimize=True)
    listed = [kind for kind in KINDS for _ in range(kind.numbers)]
    writer = ArrayWriter()
    for name in ("width", "depth", "wrinkle", "lean"):
        writer.add(name, np.array([getattr(kind, name) for kind in listed], dtype=np.float32))
    writer.add("years", np.array([kind.years for kind in listed], dtype=np.float32))
    writer.write(folder / "creases.mdca")
