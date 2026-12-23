"""Models the teeth and gums, which the template body lacks, and paints them.

Each jaw is one sheet: rows go from high in the gums down the front of the teeth, round their edges and back up, columns
go from tooth to tooth along the arch. x is to the body's left, y up and z forwards, as on the template body."""

import dataclasses

import cv2
import numpy as np
import trimesh

from landmarks import smoothstep
from sheets import GUTTER, Cage, Chart, Surface, bumps, curve, grain

SIZE = 512
ARCH = np.array([
    [0.0, 0.1478], [0.0050, 0.1472], [0.0100, 0.1450], [0.0150, 0.1405], [0.0190, 0.1345], [0.0222, 0.1265],
    [0.0246, 0.1175], [0.0262, 0.1080], [0.0270, 0.0990],
])
COLUMNS = 4
GUM_REACH = 0.0075
GROOVE = 0.0011
WIDE_OPEN = 0.03
CHARTS = {"upper": Chart(0, 0, SIZE, SIZE / 2), "lower": Chart(0, SIZE / 2, SIZE, SIZE)}


@dataclasses.dataclass(frozen=True)
class Row:
    """The teeth of one jaw. Lists go from the middle tooth to the last, lengths are in millimetres."""

    widths: tuple
    lengths: tuple
    thickness: tuple
    points: tuple
    edge: float
    inwards: float
    up: float


UPPER = Row(
    widths=(8.6, 6.7, 7.6, 7.0, 6.8, 10.0, 9.4),
    lengths=(10.4, 9.0, 10.2, 8.4, 7.9, 7.4, 7.0),
    thickness=(3.0, 2.8, 4.2, 7.5, 7.8, 9.4, 9.4),
    points=(0.0, 0.2, 1.3, 0.9, 0.7, 0.4, 0.4),
    edge=0.6577,
    inwards=0.0,
    up=1.0,
)
LOWER = Row(
    widths=(5.4, 5.9, 6.8, 7.0, 7.1, 10.8, 10.4),
    lengths=(8.8, 9.0, 10.2, 8.6, 8.0, 7.4, 7.0),
    thickness=(2.8, 2.8, 4.0, 6.6, 7.2, 9.0, 9.0),
    points=(0.0, 0.0, 0.9, 0.8, 0.6, 0.4, 0.4),
    edge=0.6618,
    inwards=0.0027,
    up=-1.0,
)


@dataclasses.dataclass
class Teeth:
    """Both jaws as one cage: which vertices are of the lower jaw, how far down the sheet each is, how much each is
    enamel, and for each jaw how far across the sheet its columns are."""

    points: np.ndarray
    quads: np.ndarray
    corners: np.ndarray
    is_lower: np.ndarray
    down: np.ndarray
    enamel: np.ndarray
    sides: list


def along_arch(row):
    """For every column: its place along the arch from -1 to 1, its tooth and how far across the tooth it is."""
    half = np.array(row.widths) / sum(row.widths)
    starts = np.concatenate([[0.0], np.cumsum(half)])
    places, teeth, across = [], [], []
    for tooth in range(len(half)):
        for column in range(COLUMNS):
            share = column / COLUMNS
            places.append(starts[tooth] + half[tooth] * share)
            teeth.append(tooth)
            across.append(share)
    places.append(1.0)
    teeth.append(len(half) - 1)
    across.append(1.0)
    places, teeth, across = np.array(places), np.array(teeth), np.array(across)
    return (
        np.concatenate([-places[:0:-1], places]), np.concatenate([teeth[:0:-1], teeth]),
        np.concatenate([across[:0:-1], across]),
    )


def jaw(row):
    """The points of a jaw's sheet by row and column, and of each how much it is enamel rather than gum."""
    places, teeth, across = along_arch(row)
    outline = curve(ARCH, np.abs(places)) * np.stack([np.sign(places), np.ones(len(places))], axis=1)
    ahead = np.gradient(outline, axis=0)
    out = np.stack([-ahead[:, 1], ahead[:, 0]], axis=1)
    out /= np.linalg.norm(out, axis=1, keepdims=True)
    out *= np.sign((out * (outline - [0.0, 0.09])).sum(axis=1))[:, None]
    of = lambda values: np.array(values)[teeth] / 1000.0
    middle = 2.0 * across - 1.0
    round_off = np.abs(middle) ** 3
    length, thick, tip = of(row.lengths), of(row.thickness), of(row.points)
    edge = length - 0.0007 * round_off - tip * (1.0 - (1.0 - np.abs(middle)) ** 1.2)
    margin = 0.0016 * round_off
    groove = GROOVE * round_off
    is_front = thick < 0.0045
    lean = np.where(is_front, 0.0, 0.0008)
    rows = [
        (-GUM_REACH, -0.0020, 0.0),
        (-GUM_REACH * 0.45, 0.0008, 0.0),
        (margin - 0.0006, 0.0009 - 0.6 * groove, 0.0),
        (margin + 0.0004, 0.0002 - groove, 1.0),
        (margin + 0.38 * (edge - margin), 0.0006 - groove, 1.0),
        (margin + 0.78 * (edge - margin), 0.0002 - groove - lean, 1.0),
        (edge, -0.0007 - groove - 2.0 * lean, 1.0),
        (edge - 0.0002 - np.where(is_front, 0.0, 0.0012), -0.45 * thick - np.where(is_front, 0.0007, 0.0), 1.0),
        (margin + 0.55 * (edge - margin), -np.where(is_front, 0.8, 1.0) * thick, 1.0),
        (margin * 0.5, -1.0 * thick - 0.0006, 0.6),
        (-GUM_REACH, -1.0 * thick - 0.0030, 0.0),
    ]
    points, enamel = [], []
    for down, forwards, is_enamel in rows:
        ground = outline + out * (np.broadcast_to(forwards, len(outline)) - row.inwards)[:, None]
        height = row.edge + row.up * (row.lengths[0] / 1000.0 - np.broadcast_to(down, len(outline)))
        points.append(np.stack([ground[:, 0], height, ground[:, 1]], axis=1))
        enamel.append(np.full(len(outline), is_enamel))
    return np.array(points), np.array(enamel)


def model():
    cage = Cage(SIZE)
    enamels, lower, downs, sides = [], [], [], []
    for name, row in (("upper", UPPER), ("lower", LOWER)):
        points, enamel = jaw(row)
        grid = cage.add(points)
        lengths = np.linalg.norm(np.diff(points, axis=0), axis=2).mean(axis=1)
        down = np.concatenate([[0.0], np.cumsum(lengths)]) / lengths.sum()
        across = np.linalg.norm(np.diff(points[4], axis=0), axis=1)
        side = np.concatenate([[0.0], np.cumsum(across)]) / across.sum()
        cage.sheet(grid, CHARTS[name], 0, flip=name == "upper", u=side, v=down)
        enamels.append(enamel.ravel())
        lower.append(np.full(enamel.size, name == "lower"))
        downs.append(np.broadcast_to(down[:, None], enamel.shape).ravel())
        sides.append(side)
    points, quads, corners, _ = cage.finish()
    return Teeth(points, quads, corners, np.concatenate(lower), np.concatenate(downs), np.concatenate(enamels), sides)


def from_middle(sides):
    """For every column of texels, how far it is from the middle of its tooth, from 0 to 1 where the next tooth starts."""
    result = []
    for name, side in zip(CHARTS, sides):
        chart = CHARTS[name]
        across = (np.arange(SIZE) + 0.5 - chart.left - GUTTER) / (chart.right - chart.left - 2 * GUTTER)
        column = np.interp(across, side, np.arange(len(side))) - (len(side) - 1) / 2
        result.append(np.abs(2.0 * ((np.abs(column) / COLUMNS) % 1.0) - 1.0))
    return np.repeat(np.array(result), SIZE // 2, axis=0)


def paint(teeth, path):
    """Writes the colours and the relief of `teeth`."""
    surface = Surface(teeth.points, teeth.quads, teeth.corners, SIZE)
    known = surface.of_cage(np.concatenate([teeth.points, teeth.enamel[:, None], teeth.down[:, None]], axis=1))
    places, enamel, down = known[..., :3], known[..., 3], known[..., 4]
    _, y, z = np.moveaxis(places, 2, 0) * 1000
    is_upper = (np.arange(SIZE) < SIZE / 2)[:, None]
    edge = np.where(is_upper, UPPER.edge, LOWER.edge) * 1000
    length = np.abs(y - edge)
    is_enamel = smoothstep(0.42, 0.58, enamel)
    ivory, neck, rim = (np.array(tone) for tone in ((226, 216, 196), (205, 184, 150), (198, 200, 196)))
    cream = ivory + (neck - ivory) * smoothstep(5.0, 10.5, length)[..., None] * 0.8
    cream = cream + (rim - cream) * ((1.0 - smoothstep(0.2, 1.8, length)) * smoothstep(118.0, 130.0, z))[..., None] * 0.6
    cream = cream * (1.0 + 0.018 * grain(SIZE, 5, 3) + 0.010 * grain(SIZE, 1.5, 4))[..., None]
    flesh = np.array((176, 92, 88)) * (1.0 + 0.05 * grain(SIZE, 6, 5) + 0.03 * grain(SIZE, 1.2, 6))[..., None]
    colour = flesh + (cream - flesh) * is_enamel[..., None]
    side = from_middle(teeth.sides)
    gap = smoothstep(0.86, 1.0, side) * is_enamel
    colour = colour * (1.0 - gap[..., None] * np.array([0.52, 0.60, 0.66]))
    depth = 0.52 + 0.48 * smoothstep(104.0, 142.0, z)
    behind = 1.0 - 0.40 * smoothstep(0.50, 0.72, down)
    colour = colour * (depth * behind * light(teeth))[..., None]
    round_off = -0.0007 * smoothstep(0.45, 1.0, side) ** 1.5 * is_enamel - 0.0002 * (1.0 - smoothstep(0.3, 0.7, enamel))
    relief = round_off + 0.000008 * grain(SIZE, 2.2, 7) * (1.0 - is_enamel) + 0.000003 * grain(SIZE, 3.0, 8) * is_enamel
    cv2.imwrite(f"{path}_diffuse.jpg", np.uint8(np.clip(colour[..., ::-1], 0, 255)), [cv2.IMWRITE_JPEG_QUALITY, 90])
    cv2.imwrite(f"{path}_normal.jpg", bumps(relief, places)[..., ::-1], [cv2.IMWRITE_JPEG_QUALITY, 88])


def light(teeth):
    """The share of the light around that reaches each texel while the mouth is open."""
    opened = teeth.points - teeth.is_lower[:, None] * [0.0, WIDE_OPEN, 0.0]
    faces = np.concatenate([teeth.quads[:, [0, 1, 2]], teeth.quads[:, [0, 2, 3]]])
    surface = Surface(opened, teeth.quads, teeth.corners, SIZE)
    return surface.occlusion(trimesh.Trimesh(opened, faces, process=False))
