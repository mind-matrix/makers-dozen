"""Finishes a garment's texture: what of it is shade, relief, trim, a shirt worn under it or its own fittings, without
any colour. The application paints it with the cloth and the colours the player picks.

`<name>_shade.jpg` is how much of the light that falls on it plain cloth would give back, `PLAIN` where it lies flat.
`<name>_zones.jpg` holds where trim is in red, clothes worn under the garment in green and its fittings, such as
buttons, in blue. `<name>_panels.png` is the number of the panel each place belongs to, and `<name>_normal.jpg` the
relief of folds, seams and stitches.
"""

import dataclasses
import enum

import cv2
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
from scipy.spatial import cKDTree

from cuts import push_pull
from export_skins import rasterize
from landmarks import smoothstep

PLAIN = 178.0
SIZE = 1024
PANEL_SIZE = 256
SEAM_DEPTH = 0.0007
SEAM_WIDTH = 0.0022
STITCH_WIDTH = 0.0011
STITCH_DEPTH = 0.0004
RIB_DEPTH = 0.0009
RIM_STEP = 0.001
FAR = 0.25


class Rim(enum.IntEnum):
    """What the cloth ends at."""

    NECK = 0
    ARMHOLE = 1
    CUFF = 2
    FRONT = 3
    HEM = 4
    WAIST = 5


@dataclasses.dataclass
class Finish:
    """How a garment is finished. `bands` are the widths in metres of the trim along its rims, `ribs` how wide the ribs
    of that trim are, 0 for none, `stitches` how far from its rims rows of stitches run, and `seams` whether the seams
    between its panels have to be drawn, because the outfit's own relief has none."""

    bands: dict = dataclasses.field(default_factory=dict)
    ribs: float = 0.0
    stitches: dict = dataclasses.field(default_factory=dict)
    seams: bool = True


def rims_by_kind(points, quads, on_arms, is_top):
    """The edges the cloth ends at, as pairs of vertices, by what they are."""
    sides = np.sort(np.concatenate([quads[:, [k, (k + 1) % 4]] for k in range(4)]), axis=1)
    sides, uses = np.unique(sides[sides[:, 0] != sides[:, 1]], axis=0, return_counts=True)
    rim = sides[uses == 1]
    middle = points[rim].mean(axis=1)
    way = np.abs(points[rim[:, 1]] - points[rim[:, 0]])
    top, low = points[:, 1].max(), points[:, 1].min()
    is_level = way[:, 1] < np.hypot(way[:, 0], way[:, 2])
    kinds = np.full(len(rim), Rim.FRONT)
    if is_top:
        kinds[is_level & (middle[:, 1] < low + 0.12)] = Rim.HEM
        kinds[(middle[:, 1] > top - 0.13) & (np.hypot(middle[:, 0], middle[:, 2]) < 0.13)] = Rim.NECK
        kinds[on_arms[rim].mean(axis=1) > 0.5] = Rim.CUFF
        kinds[(kinds == Rim.FRONT) & (np.abs(middle[:, 0]) > 0.10) & (middle[:, 1] > 0.30)] = Rim.ARMHOLE
    else:
        kinds[:] = np.where(middle[:, 1] > (top + low) / 2, Rim.WAIST, Rim.HEM)
    return {kind: rim[kinds == kind] for kind in Rim if (kinds == kind).any()}


class Sheet:
    """The texture of a garment of `side` metres while it is painted. `surface` are its points at rest, which the
    vertices with the coordinates `uvs` take from `sources`."""

    def __init__(self, surface, sources, uvs, triangles, side, rims):
        self.side = side
        self.texel = side / SIZE
        places, covered = rasterize(uvs, triangles, surface[sources], SIZE)
        self.places = places
        self.shown = covered > 0
        self.rims = rims
        self.surface = surface
        self.shade = np.ones((SIZE, SIZE), dtype=np.float32)
        self.relief = np.zeros((SIZE, SIZE), dtype=np.float32)
        self.trim = np.zeros((SIZE, SIZE), dtype=np.float32)
        self.near = {}

    def from_rim(self, kind):
        """How far every texel is from the rim `kind`, and how far along it the closest point is."""
        if kind not in self.near:
            distance, along = np.full((SIZE, SIZE), FAR, dtype=np.float32), np.zeros((SIZE, SIZE), dtype=np.float32)
            if kind in self.rims:
                points, lengths = self._sampled(self.rims[kind])
                found, index = cKDTree(points).query(self.places[self.shown], distance_upper_bound=FAR, workers=2)
                known = index < len(points)
                values = np.zeros(len(found), dtype=np.float32)
                values[known] = lengths[index[known]]
                distance[self.shown], along[self.shown] = np.minimum(found, FAR), values
            self.near[kind] = distance, along
        return self.near[kind]

    def _sampled(self, edges):
        """Points along `edges` and how far along each lies, following each chain of them."""
        follow = {}
        for a, b in edges:
            follow.setdefault(a, []).append(b)
            follow.setdefault(b, []).append(a)
        starts = sorted(follow, key=lambda vertex: len(follow[vertex]))
        seen, points, lengths, passed = set(), [], [], 0.0
        for start in starts:
            at = start
            while True:
                after = [other for other in follow[at] if (min(at, other), max(at, other)) not in seen]
                if not after:
                    break
                seen.add((min(at, after[0]), max(at, after[0])))
                here, there = self.surface[at], self.surface[after[0]]
                length = np.linalg.norm(there - here)
                steps = np.arange(0.0, length, RIM_STEP)
                points.append(here + (there - here) * (steps / max(length, 1e-9))[:, None])
                lengths.append(passed + steps)
                passed += length
                at = after[0]
        return np.concatenate(points), np.concatenate(lengths)

    def groove(self, distance, width, depth, darkness):
        """Presses a line into the cloth where `distance` is 0."""
        width = max(width, self.texel * 0.7)
        line = np.exp(-((distance / width) ** 2))
        self.relief -= depth * line
        self.shade *= 1.0 - darkness * line

    def band(self, kind, width, rib):
        """Trims the rim `kind` with a band, knitted in ribs when `rib` is their width."""
        distance, along = self.from_rim(kind)
        inside = 1.0 - smoothstep(width - self.texel, width + self.texel, distance)
        self.trim = np.maximum(self.trim, inside)
        self.groove(distance - width, SEAM_WIDTH, SEAM_DEPTH, 0.16)
        if rib > 0.0:
            wave = 0.5 + 0.5 * np.cos(2.0 * np.pi * along / max(rib, 3.0 * self.texel))
            self.relief += RIB_DEPTH * inside * wave
            self.shade *= 1.0 - 0.20 * inside * (1.0 - wave)

    def stitch(self, kind, inset):
        distance, _ = self.from_rim(kind)
        self.groove(distance - inset, STITCH_WIDTH, STITCH_DEPTH, 0.13)

    def seams(self, island):
        """Presses in the seams between the panels, whose numbers are in `island`, but not the rims."""
        inside = distance_transform_edt(island >= 0) * self.texel
        for number in np.unique(island[island >= 0]):
            own = island == number
            inside[own] = distance_transform_edt(np.pad(own, 1))[1:-1, 1:-1][own] * self.texel
        rim = np.min([self.from_rim(kind)[0] for kind in self.rims], axis=0) if self.rims else FAR
        line = np.exp(-((inside / max(SEAM_WIDTH, self.texel)) ** 2)) * smoothstep(0.004, 0.012, rim)
        self.relief -= SEAM_DEPTH * line
        self.shade *= 1.0 - 0.16 * line

    def slopes(self):
        """How the relief tilts the cloth to the right and up, per texel."""
        height = push_pull(self.relief[..., None], self.shown.astype(np.float32))[..., 0]
        return -np.gradient(height, axis=1) / self.texel, np.gradient(height, axis=0) / self.texel


def islands_picture(uvs, triangles, panel_of, size):
    """The number of the panel at each texel, -1 where there is none."""
    values, covered = rasterize(uvs, triangles, panel_of[:, None].astype(np.float32), size)
    return np.where(covered > 0, np.round(values[..., 0]).astype(int), -1)


def nearest_filled(island):
    """`island` with every texel outside of the panels given the number of the closest one."""
    index = distance_transform_edt(island < 0, return_distances=False, return_indices=True)
    return island[tuple(index)]


def moved_picture(picture, uvs, triangles, old, shown):
    """`picture` as it looks after its panels moved from the coordinates `old` to `uvs`."""
    where, _ = rasterize(uvs, triangles, old, SIZE)
    height, width = picture.shape[:2]
    lookup = np.float32(where * [width, height] - 0.5)
    factor = width / SIZE
    small = cv2.GaussianBlur(picture, (0, 0), 0.35 * factor) if factor > 1.2 else picture
    moved = cv2.remap(small, lookup[..., 0], lookup[..., 1], cv2.INTER_LINEAR, borderMode=cv2.BORDER_REPLICATE)
    moved = moved.reshape(SIZE, SIZE, -1)
    return push_pull(moved, shown.astype(np.float32))


def turned_normals(normals, uvs, triangles, old, shown):
    """The relief `normals`, rows of slopes to the right and up, moved and turned with the panels."""
    moved = moved_picture(normals, uvs, triangles, old, shown)
    where, _ = rasterize(uvs, triangles, old, SIZE)
    # The turn of a panel is how its old coordinates change from texel to texel of the new texture.
    across, down = np.gradient(where, axis=1), np.gradient(where, axis=0)
    unit = lambda way: way / np.maximum(np.linalg.norm(way, axis=2, keepdims=True), 1e-12)
    across, down = unit(across), unit(down)
    slope = np.stack([moved[..., 0], -moved[..., 1]], axis=-1)
    turned = np.stack([(slope * across).sum(axis=2), -(slope * down).sum(axis=2)], axis=-1)
    return turned * shown[..., None]


def save(path, sheet, slopes, under, fittings, island):
    """Writes the four pictures of a garment."""
    known = sheet.shown.astype(np.float32)
    filled = lambda picture: push_pull(np.float32(picture)[..., None], known)[..., 0]
    shade = np.uint8(np.clip(filled(sheet.shade) * PLAIN, 0, 255))
    Image.fromarray(shade).save(f"{path}_shade.jpg", quality=90, optimize=True)
    zones = np.stack([filled(sheet.trim * (1.0 - under)), filled(under), filled(fittings)], axis=-1)
    Image.fromarray(np.uint8(np.clip(zones * 255, 0, 255))).save(
        f"{path}_zones.jpg", quality=88, optimize=True, subsampling=0)
    own = sheet.slopes()
    normals = np.stack([slopes[..., 0] + own[0], slopes[..., 1] + own[1], np.ones((SIZE, SIZE))], axis=-1)
    normals *= sheet.shown[..., None] + (1 - sheet.shown[..., None]) * [0.0, 0.0, 1.0]
    normals /= np.linalg.norm(normals, axis=2, keepdims=True)
    Image.fromarray(np.uint8(np.clip(normals * 127.5 + 128.0, 0, 255))).save(
        f"{path}_normal.jpg", quality=92, optimize=True)
    Image.fromarray(np.uint8(nearest_filled(island))).save(f"{path}_panels.png", optimize=True)
